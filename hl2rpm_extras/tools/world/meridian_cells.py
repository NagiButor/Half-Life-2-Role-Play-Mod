#!/usr/bin/env python3
"""Project City-27 into local Source maps and emit an optional two-map test.

Coordinates in world_layout.json are metres. All maps share the same integral
Hammer lattice. Round the two global endpoints before subtracting an origin.
"""
from __future__ import annotations

import argparse
import csv
import json
import math
from pathlib import Path
import re
import sys

ROOT = Path(__file__).resolve().parent
sys.path.insert(0, str(ROOT.parent))
from source_vmf import Level

DEMO = {"station": "rpm_gate_station", "plaza": "rpm_gate_plaza"}


def symbol(value: str) -> str:
    if not isinstance(value, str) or not re.fullmatch("[a-z0-9_]{1,30}", value, re.ASCII):
        raise ValueError(f"Expected a simple Source identifier, got {value!r}")
    return value


def lattice(value: float) -> int:
    if not math.isfinite(value):
        raise ValueError("World coordinates must be finite")
    return math.floor(value + .5)


def project(layout: dict) -> dict:
    frame = layout["frame"]
    units = float(frame["hu_per_m"])
    limit = int(frame["coordinate_limit_hu"])
    if (frame["units"] != "m" or not math.isfinite(units) or not 0 < units < 1000
            or limit <= 256 or limit > 16384):
        raise ValueError("Invalid frame")
    cells, links = {}, {}
    used = set(DEMO.values())
    for entry in layout["maps"]:
        name, bsp = symbol(entry["id"]), symbol(entry["bsp"])
        if name in cells or bsp in used:
            raise ValueError(f"Duplicate cell or BSP {name}/{bsp}")
        used.add(bsp)
        x0, y0, x1, y1 = entry["rect"]
        if x1 <= x0 or y1 <= y0:
            raise ValueError(f"Non-positive dimensions for {name}")
        rect = [lattice(value * units) for value in (x0, y0, x1, y1)]
        origin = [lattice(.5 * (a + b) * units) for a, b in ((x0, x1), (y0, y1))]
        local = [value - origin[i % 2] for i, value in enumerate(rect)]
        if any(abs(d) >= limit for d in local) or any(abs(x) > 2**23 for x in rect):
            raise ValueError(f"Out of bounds on {name}")
        cells[name] = dict(map=bsp, origin=origin, local_bounds=local, links=[])

    def connect(key, a, b, point, kind, *, destination=None):
        if key in links or a not in cells or b not in cells or a == b:
            raise ValueError(f"Invalid transition {key}")
        anchors = {}
        landmark = symbol("rpm_" + key)
        for start, end in ((a, b), (b, a)):
            info = cells[start]
            anchor = destination if destination is not None and start == b else point
            local = [p - q for p, q in zip(anchor, info["origin"])]
            lo, hi = info["local_bounds"][:2], info["local_bounds"][2:]
            if not all(i <= v <= j for i, v, j in zip(lo, local, hi)):
                raise ValueError(f"Landmark {key} outside {start}")
            anchors[start] = local
            info["links"].append(dict(id=key, to=cells[end]["map"], landmark=landmark, xy=local))
        links[key] = dict(a=a, b=b, landmark=landmark, at=point, anchors=anchors, kind=symbol(kind))

    for edge in layout["transitions"]:
        key, a, b = (symbol(edge[k]) for k in ("id", "a", "b"))
        if key.startswith("d_"):
            raise ValueError("The d_ prefix is reserved for discrete doorways")
        if edge["type"] == "ride":
            raise ValueError("Vehicle travel belongs in services")
        x, y = edge["at"]
        connect(key, a, b, [lattice(d * units) for d in (x, y)], edge["type"])

    # Rooms share the parent's Hammer lattice. Their footprints may overlap
    # the parent cell, and each exit may return to a different street door.
    def hammer(values, n=2):
        if (not isinstance(values, list) or len(values) != n
                or any(type(v) is not int or abs(v) >= limit for v in values)):
            raise ValueError(f"Expected {n} local Hammer coordinates, got {values!r}")
        return values

    rooms = [(item, "interior") for item in layout.get("interiors", [])]
    rooms.extend((item, "outdoor") for item in layout.get("subareas", []))
    # An apartment can belong to a canal bank reached through another
    # street. Resolve local origins only after resolving their parents.
    while rooms:
        ready = next((i for i, (r, _) in enumerate(rooms) if symbol(r["parent"]) in cells), None)
        if ready is None:
            raise ValueError(f"Unknown or cyclic parent for {[r['id'] for r, _ in rooms]}")
        room, kind = rooms.pop(ready)
        name, bsp, parent = (symbol(room[k]) for k in ("id", "bsp", "parent"))
        if parent not in cells or name in cells or bsp in used or not room["entrances"]:
            raise ValueError(f"Invalid room or subarea {name}/{bsp}")
        used.add(bsp)
        bounds = hammer(room["bounds_hu"], 4)
        if bounds[0] >= bounds[2] or bounds[1] >= bounds[3]:
            raise ValueError(f"Non-positive dimensions for {name}")
        outer = cells[parent]["origin"]
        origin = [o + v for o, v in zip(outer, hammer(room["offset_hu"]))]
        if any(abs(v + origin[i % 2]) > 2**23 for i, v in enumerate(bounds)):
            raise ValueError(f"Out of bounds on {name}")
        cells[name] = dict(map=bsp, origin=origin, local_bounds=bounds, links=[])
        for door in room["entrances"]:
            key = "d_" + symbol(door["id"])
            if key.startswith("d_ride_"):
                raise ValueError("The ride_ prefix is reserved for a scheduled service")
            symbol("rpm_" + key + "_entry")
            point = [o + v for o, v in zip(outer, hammer(door["xy_hu"]))]
            connect(key, parent, name, point, kind)
            outer_z, inner_z = hammer(door.get("z_hu", [0, 0]))
            links[key]["floor"] = {parent: outer_z, name: inner_z}
    if not cells:
        raise ValueError("Empty world")
    reached = {next(iter(cells))}
    for _ in cells:
        for link in links.values():
            pair = {link["a"], link["b"]}
            if reached & pair:
                reached.update(pair)
    if reached != cells.keys():
        raise ValueError(f"Unreachable cells {sorted(cells.keys() - reached)}")
    # A lift is one way and may skip a stretch of city. Reachability on
    # foot above must still hold if the player misses the last departure.
    for service in layout.get("services", []):
        a, b = symbol(service["from"]), symbol(service["to"])
        key = "d_ride_" + symbol(service["id"])
        symbol("rpm_" + key + "_entry")
        minutes = service["minutes"]
        if a not in cells or b not in cells or type(minutes) is not int or not 1 <= minutes <= 1440:
            raise ValueError(f"Invalid service {key}")
        def stop(cell, stop_name):
            local = hammer(service[stop_name], 3)
            return [v + u for v, u in zip(local[:2], cells[cell]["origin"])], local[2]
        start, floor_a = stop(a, "board_hu")
        end, floor_b = stop(b, "arrive_hu")
        connect(key, a, b, start, "ride", destination=end)
        links[key].update(arrive=end, floor={a: floor_a, b: floor_b},
                          ticket=symbol(service["ticket"]), minutes=minutes)
        if "interval" in service or "first" in service:
            period, phase = service.get("interval"), service.get("first")
            if ("departure" in service or type(period) is not int or not 1 <= period <= 1440
                    or 1440 % period or type(phase) is not int or not 0 <= phase < period):
                raise ValueError(f"Invalid repeating timetable for {key}")
            links[key].update(interval=period, first=phase)
        else:
            links[key]["departure"] = symbol(service.get("departure"))
    return dict(version=1, hu_per_m=units, coordinate_limit=limit, cells=cells, links=links)


def manifest(world: dict, include_demo: bool) -> str:
    """Small ASCII catalog read once on map initialization, no JSON parser in the game."""
    rows = ['"Meridian"', '{', '\t"version" "1"', f'\t"hu_per_m" "{world["hu_per_m"]}"']
    for demo in ([False, True] if include_demo else [False]):
        for key, cell in world["cells"].items():
            if demo and key not in DEMO:
                continue
            name = DEMO[key] if demo else cell["map"]
            rows.extend([f'\t"{name}"', '\t{', f'\t\t"x" "{cell["origin"][0]}"',
                         f'\t\t"y" "{cell["origin"][1]}"', '\t\t"links"', '\t\t{'])
            for link in cell["links"]:
                if demo and link["id"] != "t01":
                    continue
                target = DEMO["plaza" if key == "station" else "station"] if demo else link["to"]
                rows.append(f'\t\t\t"{link["landmark"]}" "{target}"')
            rows.append('\t\t}')
            departures = [edge for edge in world["links"].values()
                          if not demo and edge["kind"] == "ride" and edge["a"] == key]
            if departures:
                rows.extend(['\t\t"departures"', '\t\t{'])
                for edge in departures:
                    dx, dy = (to - start for to, start in zip(edge["arrive"], edge["at"]))
                    rows.extend([f'\t\t\t"{edge["landmark"]}"', '\t\t\t{',
                                 f'\t\t\t\t"ticket" "{edge["ticket"]}"'])
                    times = ("interval", "first") if "interval" in edge else ("departure",)
                    rows.extend(f'\t\t\t\t"{k}" "{edge[k]}"' for k in times)
                    rows.extend([f'\t\t\t\t"minutes" "{edge["minutes"]}"',
                                 f'\t\t\t\t"dx" "{dx}"',
                                 f'\t\t\t\t"dy" "{dy}"', '\t\t\t}'])
                rows.append('\t\t}')
            rows.append('\t}')
    return '\n'.join([*rows, '}', ''])


def export(world: dict, out: Path, demo: bool) -> None:
    out.mkdir(parents=True, exist_ok=True)
    (out / "meridian_cells.txt").write_text(manifest(world, demo), encoding="ascii")
    (out / "coordinates.json").write_text(json.dumps(world, indent=2) + "\n", encoding="utf-8")
    with (out / "anchors.csv").open("w", newline="", encoding="utf-8") as f:
        writer = csv.writer(f)
        writer.writerow("link bsp target landmark x y origin_x origin_y".split())
        for cell in world["cells"].values():
            for link in cell["links"]:
                writer.writerow([link["id"], cell["map"], link["to"], link["landmark"],
                                 *link["xy"], *cell["origin"]])
    if demo:
        for name, bsp in DEMO.items():
            checkpoint(world, name).write(out / f"{bsp}.vmf")


class Gate(Level):
    """Geometry offsets are measured from t01 in both instances of the checkpoint."""
    def __init__(self, anchor, world_origin):
        super().__init__()
        self.anchor = anchor
        self.world_origin = world_origin

    def at(self, p):
        return self.anchor[0] + p[0], self.anchor[1] + p[1], p[2]

    def brush(self, lo, hi, material, lightmap=16):
        # Source bakes brush UVs, so the two copies must differ by the
        # same shift as their world coordinates to avoid a texture jump.
        solid = super().brush(self.at(lo), self.at(hi), material, lightmap)
        dx, dy = self.world_origin
        for axes, shift in (("1 0 0", dx), ("0 1 0", dy), ("0 -1 0", -dy)):
            solid = solid.replace(f"[{axes} 0]", f"[{axes} {(4 * shift) % 4096}]")
        return solid

    def entity(self, name, origin=None, **kwargs):
        super().entity(name, None if origin is None else self.at(origin), **kwargs)


def checkpoint(world: dict, key: str) -> Gate:
    """Make a short playable, bidirectional crossing. This is not a production district."""
    edge = world["links"]["t01"]
    if {edge["a"], edge["b"]} != set(DEMO):
        raise ValueError("Demo requires t01 connecting station and plaza")
    side = -1 if key == "station" else 1
    target = DEMO["plaza" if side < 0 else "station"]
    anchor = edge["anchors"][key]
    if max(abs(x) for x in anchor) + 1920 >= world["coordinate_limit"]:
        raise ValueError("No room for the crossing at this anchor")
    level = Gate(anchor, world["cells"][key]["origin"])
    concrete = "concrete/concretefloor005a"
    brick = "brick/brickwall001a"
    steel = "metal/metalwall014a"
    wood = "wood/woodfloor001a"
    sky = "tools/toolsskybox"
    # Each entrance has a return wall. From inside neither trigger can
    # see the far end of the other BSP. Reuse the full return walls
    # and approaches in both maps, then build each district only once.
    x0, x1 = (-1792, 864) if side < 0 else (-864, 1792)
    level.box((x0-16, -896, -48), (x1+16, 896, 0), concrete)
    level.box((x0-16, -896, 768), (x1+16, 896, 784), sky)
    level.box((x0-16, -896, 0), (x0, 896, 768), sky)
    level.box((x1, -896, 0), (x1+16, 896, 768), sky)
    for y in (-896, 880):
        level.box((x0, y, 0), (x1, y+16, 768), sky)
    level.entity("light_environment", (0, -256, 592), angles="0 115 0", pitch=-45,
                 _light="255 223 181 475", _ambient="166 188 219 105",
                 _ambientHDR="-1 -1 -1 1", _lightHDR="-1 -1 -1 1",
                 _lightscaleHDR=1, _AmbientScaleHDR=1, SunSpreadAngle=3)

    def prop(model, pos, yaw=0, solid=6):
        kind = ("prop_dynamic_override" if model in ("props_c17/oildrum001", "props_c17/bench01a")
                else "prop_static")
        level.entity(kind, pos, model=f"models/{model}.mdl", angles=f"0 {yaw} 0",
                     solid=solid, skin=0, fademindist=-1, fademaxdist=0, disableshadows=0)

    for s in (-1, 1):
        def wall(x, xend, ya, yb, z, zend, material):
            a, b = sorted((s*x, s*xend))
            level.box((a, ya, z), (b, yb, zend), material)

        wall(652, 790, -354, 354, 0, 345, "concrete/concretewall020a")
        wall(640, 802, -362, 362, 345, 366, "metal/metalroof008a")
        wall(634, 652, -160, 160, 0, 216, "metal/metalgate001a")
        wall(614, 652, -180, 180, 216, 232, "metal/metalwall014a")
        for y in (-176, 160):
            wall(623, 652, y, y+16, 0, 216, steel)
        for y in (-307, 276):
            wall(620, 652, y, y+31, 0, 26, "concrete/concretewall001a")
            wall(631, 652, y+6, y+24, 26, 345, "metal/metalwall001a")
        prop("props_trainstation/trainstation_clock001", (s*646, 0, 278), 180 if s > 0 else 0, 0)
        prop("props_c17/oildrum001", (s*598, -240, 0))
        prop("props_c17/oildrum001", (s*614, -204, 0))
        prop("props_c17/bench01a", (s*608, 227, 20), 180 if s > 0 else 0)
        level.entity("light", (s*578, 0, 210), _light="226 214 180 122",
                     _constant_attn=0, _linear_attn=0, _quadratic_attn=1)
        wall(580, 615, -64, 64, 218, 230, "metal/metalwall014a")
        wall(585, 603, -28, 28, 216, 218, "metal/metalwall001a")

    # Identical covered inspection lane, with the crossing inside.
    for sign in (-1, 1):
        a, b = sorted((sign*112, sign*880))
        level.box((-352, a, 0), (352, b, 344), brick)
        a, b = sorted((sign*94, sign*112))
        for x in range(-336, 337, 112):
            level.box((x-8, a, 0), (x+8, b, 214), steel)
        a, b = sorted((sign*86, sign*112))
        level.box((-352, a, 0), (352, b, 13), concrete)
        a, b = sorted((sign*840, sign*880))
        level.box((x0, a, 0), (x1, b, 248), brick)
    level.box((-352, -112, 214), (352, 112, 344), concrete)
    level.box((-364, -880, 344), (364, 880, 361), steel)
    for x in (-224, 0, 224):
        level.box((x-9, -102, 200), (x+9, 102, 214), steel)
        level.box((x-14, -22, 191), (x+14, 22, 201), "metal/metalwall001a")
        level.entity("light", (x, 0, 178), _light="248 194 135 195",
                     _constant_attn=0, _linear_attn=0, _quadratic_attn=1)
    # A simple lintel and alternating bollards reduce the visible
    # boundary. Keep 144+ units down the middle clear in both cells.
    for x in (-384, 384):
        for y in (-184, 184):
            level.box((x-21, y-21, 0), (x+21, y+21, 50), concrete)
            level.box((x-9, y-9, 50), (x+9, y+9, 108), steel)
    for x in (x0+12, x1-12):
        level.box((x-12, -840, 0), (x+12, 840, 314), brick)

    def sidebox(a, b, y0, y1, z0, z1, mat):
        p, q = sorted((side * a, side * b))
        level.box((p, y0, z0), (q, y1, z1), mat)

    if side < 0:
        # Covered brick platform and metal ribs on the west side.
        sidebox(842, 1700, 256, 806, 0, 12, concrete)
        sidebox(832, 1712, 220, 832, 294, 312, "metal/metalroof008a")
        for x in range(882, 1700, 200):
            sidebox(x-11, x+11, 286, 308, 12, 294, steel)
            sidebox(x-22, x+22, 265, 329, 12, 41, concrete)
            sidebox(x-13, x+13, 226, 820, 271, 294, steel)
        for y in (440, 610):
            sidebox(854, 1200, y, y+44, 12, 36, wood)
        prop("props_c17/bench01a", (-1390, 592, 32), -90)
        prop("props_c17/bench01a", (-1472, 592, 32), -90)
        prop("props_trainstation/trashcan_indoor001b", (-1345, 575, 32))
        prop("props_c17/utilitypole01a", (-1024, -370, 0), 0)
        prop("props_wasteland/coolingtank02", (-1450, -470, 201))
        sidebox(1090, 1350, -820, -410, 0, 400, brick)
    else:
        # Raised plaza with a contrasting central stone plinth.
        for i in range(4):
            sidebox(980 + 23*i, 1540 - 23*i, 168 + 23*i, 728 - 23*i, 12*i, 12*(i+1), concrete)
        prop("props_c17/fountain_01", (1260, 448, 48), 0)
        prop("props_c17/bench01a", (990, -252, 20), 90)
        prop("props_c17/bench01a", (1070, -252, 20), 90)
        prop("props_vehicles/car004a", (1260, -496, 25), 18)
        prop("props_c17/utilitypole01a", (1480, -128, 0), 45)
        for x in range(650, 1651, 250):
            sidebox(x-28, x+28, -766, -692, 0, 336, brick)
        sidebox(604, 1696, -790, -668, 336, 388, concrete)

    for x in (-480, 0, 480, side * 1300):
        level.entity("env_cubemap", (x, 0, 82), cubemapsize=6)
    level.entity("info_player_start", (side * 480, -584, 8), angles="0 90 0")
    level.entity("info_landmark", (0, 0, 8), targetname=edge["landmark"])
    level.trigger("trigger_transition", (-246, -108, 1), (246, 108, 210),
                  targetname=edge["landmark"])
    rear = -side * 72
    level.trigger("trigger_changelevel", (rear-16, -108, 0), (rear+16, 108, 212),
                  map=target, landmark=edge["landmark"], spawnflags=0)
    return level


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("output", type=Path)
    parser.add_argument("--layout", type=Path, default=ROOT / "world_layout.json")
    parser.add_argument("--demo", action="store_true", help="Also write the two t01 fixtures")
    args = parser.parse_args()
    world = project(json.loads(args.layout.read_text(encoding="utf-8-sig")))
    export(world, args.output, args.demo)
    print(f"{len(world['cells'])} cells, {len(world['links'])} connections, {args.output}")


if __name__ == "__main__":
    main()
