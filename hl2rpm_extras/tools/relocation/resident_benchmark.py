"""Build a disposable comparison BSP with all three rooms resident.

This is a timing fixture only. It has no campaign logic. Preserve the
square in place, reuse its sky camera and fog for the entire level and
keep each indoor shell PVS-isolated. Source supports one 3D skybox per
view. Local E doors teleport in the same BSP in place of changelevel.
"""
from __future__ import annotations

import re
from itertools import count

from architecture import District, dot, scalar, vec
from doorways import atlas
from luggage import left_luggage
from square import station_square
from west import western_station

SHIFT = {"square": (0, 0, 0), "station": (0, 3584, 0), "luggage": (-2240, 3584, 0)}
SHARED = {"info_player_start", "light_environment", "env_tonemap_controller",
          "env_fog_controller", "sky_camera"}
REMOVE = {"trigger_changelevel", "trigger_transition", "info_landmark"}
PROPERTY = re.compile(r'"(\w+)" "([^"]*)"')
VEC = re.compile(r'\(([^()]*)\)')


def translate(solid, shift, ids, nodes):
    def offset(text):
        x, y, z = map(float, text.split())
        return vec(coord + step for coord, step in zip((x, y, z), shift))

    def update(match):
        key, value = match.groups()
        if key == "id":
            value = next(ids)
        elif key == "nodeid":
            value = next(nodes)
        elif key == "plane":
            value = VEC.sub(lambda m: "(" + offset(m[1]) + ")", value)
        elif key == "origin":
            value = offset(value)
        elif key in ("uaxis", "vaxis"):
            # Lock brush UVs during translation, including fitted signs.
            axis, scale = value[1:].split("] ")
            x, y, z, t = map(float, axis.split())
            move = dot((x, y, z), shift) / float(scale)
            value = f"[{vec((x,y,z))} {scalar(t - move)}] {scale}"
        return f'"{key}" "{value}"'
    return PROPERTY.sub(update, solid)


def resident():
    maps = {"square": station_square(), "station": western_station(include_skyline=False),
            "luggage": left_luggage()}
    result = District(maps["square"].sky)
    numbers = count(1)
    pairs = {}
    for name, level in maps.items():
        level.finish()
        for ent in level.entities:
            kv = dict(PROPERTY.findall(ent))
            if kv["classname"] == "info_target" and kv["targetname"].endswith("_entry"):
                pairs.setdefault(kv["targetname"][:-6], []).append(name)
    # Seal any route leading outside the three-cell comparison. Each
    # included entrance must still be present exactly once in the fixture.
    external = {}
    for link in atlas()["links"].values():
        a, b = link["a"], link["b"]
        if (a in maps) != (b in maps) and link["landmark"].startswith("rpm_d_"):
            external[link["landmark"]] = a if a in maps else b
    for route, cell in external.items():
        if pairs.pop(route, None) != [cell]:
            raise ValueError(f"Unexpected external exit: {route}")
    if len(pairs) != 3 or any(len(cells) != 2 for cells in pairs.values()):
        raise ValueError(pairs)
    for name, level in maps.items():
        shift = SHIFT[name]
        result.materials.update(level.materials)
        result.props.update(level.props)
        result.static_count += level.static_count
        result.dynamic_count += level.dynamic_count
        result.detail_count += level.detail_count
        result.solids.extend(translate(s, shift, result.ids, numbers) for s in level.solids)
        for node in sorted(level._nodes):
            result._nodes.add(tuple(x + a for x, a in zip(node, shift)))
        for ent in level.entities:
            kv = dict(PROPERTY.findall(ent))
            kind = kv["classname"]
            if kind in REMOVE or (name != "square" and kind in SHARED):
                continue
            if kind == "info_target" and kv.get("targetname") in (route + "_entry" for route in external):
                continue
            leaf = kv.get("targetname", "").removesuffix("_use")
            if kind == "func_button" and leaf in external:
                ent = ent.replace('"func_button"', '"func_brush"')
                ent = re.sub(rf'"OnPressed" "{re.escape(leaf)}_travel,[^"]*"', "", ent)
                ent = re.sub(r'"spawnflags" "[0-9]+"', '"spawnflags" "0"', ent)
            for door, cells in pairs.items():
                if name not in cells:
                    continue
                if kind == "info_target" and kv["targetname"] == door + "_entry":
                    ent = ent.replace('"info_target"', '"point_teleport"\n\t"target" "!player"')
                    ent = ent.replace(door + "_entry", door + "_" + name)
                if kind == "func_button" and kv.get("targetname") == door + "_use":
                    other = next(c for c in cells if c != name)
                    ent = ent.replace(door + "_travel,ChangeLevel,", door + "_" + other + ",Teleport,")
                    ent = ent.replace(door + "_use", door + "_use_" + name)
            result.entities.append(translate(ent, shift, result.ids, numbers))
    return result


# Each sample has a clear player hull. Keep the last stop out of the
# warm-up period. The moving shot uses the engine's own camera driver.
ROUTES = {
    "square": (("view", 0, 938, 4, -4, -90), ("look", -211, -736, -40, -7, 50),
               ("bridge", 874, -642, -46, -8, 132)),
    "station": (("view", -139, 932, 1, -4, -81), ("look", -119, 245, 2, -3, -69),
                ("hall", 338, -860, 1, 0, 134)),
    "luggage": (("view", 614, 128, 4, 2, 180), ("look", 41, 143, 2, -1, -100),
                ("store", -283, 303, 1, 1, -36)),
}


def route(room, joined):
    dx, dy, dz = SHIFT[room] if joined else (0, 0, 0)

    def position(shot):
        _, x, y, z, pitch, yaw = shot
        return f"setpos {x + dx} {y + dy} {z + dz};setang {pitch} {yaw} 0"

    shots = ROUTES[room]
    out = ["|sv_cheats 1;mat_vsync 0;fps_max 0;cl_drawhud 0;cl_showfps 0;r_drawviewmodel 0;"
           "god;notarget;noclip;sv_weather_auto 0;sv_timecycle_set_speed 0;sv_weather partlycloudy 0;"
           "sv_timecycle_set_time 13;r_weather_cloud_wind_scale 0;jpeg_quality 99;" + position(shots[0])]
    for i, shot in enumerate((shots[0], *shots)):
        name = shot[0] if i else "warm"
        flags = "shot,spin" if name == "look" else "shot"
        out.append(f"{flags}|{position(shot)};cl_weather_tour_spin_speed 22;"
                   f"cl_weather_tour_spin_pitch {shot[4]};echo BENCH_{name}")
    return "\n".join(out) + "\n"


def write_routes(out):
    out.mkdir(parents=True, exist_ok=False)
    for room in ROUTES:
        for joined in (False, True):
            label = "resident" if joined else "separate"
            (out / f"{room}_{label}.txt").write_text(route(room, joined), encoding="ascii")


if __name__ == "__main__":
    import sys
    from pathlib import Path
    if len(sys.argv) == 3 and sys.argv[1] == "--tours":
        write_routes(Path(sys.argv[2]))
    else:
        from build_campaign import MAPS, main
        MAPS.clear()
        MAPS["c27_resident"] = resident
        main()
