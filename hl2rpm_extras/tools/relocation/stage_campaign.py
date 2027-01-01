"""Assemble a local City 27 playthrough alongside an installed HL2RPM mod.

Use a new folder for each independent build. The installed mod supplies
mounted content. The preview owns its configs, cache, maps and saves.
"""
from __future__ import annotations

import argparse
import json
import os
from pathlib import Path
import re
import shutil
import struct
import subprocess
import tempfile
import sys

import mess_tin
import tailor_case
from build_campaign import MAPS
from doorways import atlas
from street_routes import check_crossings
from light_campaign import Map, meridian, sha

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "dialog_editor"))
from dlgedit import kv
from dlgedit.world.gamefs import GameFS
from dlgedit.world.mdl import sequence_names


def check_gestures(story, fs):
    """Resolve exported VCD and guard animations on the actor that plays them.

    The same animation may be present on the female citizen rig and absent
    on a worker using the male gesture library. Check the staged files so
    stale exports and the final event parameter are covered too.
    """
    by_model, models, requested = {}, {}, []
    for path in sorted((story / "scripts/npcs").glob("c27_*.txt")):
        npc = kv.parse_file(path).block("NPC")
        if not npc or not npc.get("model") or npc.get("targetname") != path.stem:
            raise ValueError(f"Invalid actor for animation check: {path.name}")
        models[path.stem] = npc.get("model")
        packages = npc.block("packages")
        for task in (packages.blocks() if packages else ()):
            gesture = task.get("arrival_gesture")
            if gesture:
                requested.append((path.stem, gesture, path.name + "/" + task.name))

    # Creation Kit scenes contain one named event per gesture. Its display
    # name is arbitrary. Source looks up the sequence in the param field.
    for path in sorted((story / "scenes/dialogs").glob("c27_*/*/*.vcd")):
        text = path.read_text(encoding="utf-8-sig")
        for event in re.finditer(r'(?im)^\s*event\s+gesture\b', text):
            body = re.match(r'\s*"[^"]*"\s*\{([^{}]*)\}', text[event.end():])
            param = body and re.search(r'(?im)^\s*param\s+"([^"]+)"', body[1])
            if not param:
                raise ValueError(f"Missing gesture parameter in {path.relative_to(story)}")
            requested.append((path.parents[1].name, param[1], path.relative_to(story)))

    missing = []
    for actor, seq, source in requested:
        model = models.get(actor)
        if not model:
            raise ValueError(f"Unknown actor {actor} in {source}")
        if model not in by_model:
            by_model[model] = {s.lower() for s, _ in sequence_names(fs, model)}
        if seq.lower() not in by_model[model]:
            missing.append(f"{source}: {actor} ({model}) lacks {seq}")
    if missing:
        raise ValueError("Unplayable gestures\n" + "\n".join(missing))
    return len(requested)


def check_graph(data, revision, count, zones):
    # AIN 37 uses a 61-byte record with ten hull heights and a uint16 zone.
    if len(data) < 12 or count <= 0 or struct.unpack_from("<iii", data) != (37, revision, count):
        raise ValueError("Wrong nodegraph version, revision or count")
    links = 12 + count * 61
    if len(data) < links + 4:
        raise ValueError("Truncated nodegraph")
    nlinks, = struct.unpack_from("<i", data, links)
    if nlinks < 0 or len(data) != links + 4 + nlinks * 14 + count * 4:
        raise ValueError("Unexpected nodegraph size")
    edges = [set() for _ in range(count)]
    for i in range(nlinks):
        a, b, human = struct.unpack_from("<hhB", data, links + 4 + 14*i)
        if a == b or not 0 <= a < count or not 0 <= b < count:
            raise ValueError("Invalid node link")
        if human & 1:  # HULL_HUMAN, bits_CAP_MOVE_GROUND
            edges[a].add(b)
            edges[b].add(a)
    # AI_NetworkManager writes Hammer node IDs after the link table.
    ids = struct.unpack_from(f"<{count}i", data, len(data) - 4 * count)
    declared = [i for zone in zones.values() for i in zone]
    if len(set(ids)) != count or sorted(ids) != sorted(declared):
        raise ValueError("Hammer nodes disagree with the compiled graph")
    pending = set(range(count))
    groups = []
    while pending:
        seed = pending.pop()
        part, work = {seed}, [seed]
        while work:
            for i in edges[work.pop()] - part:
                part.add(i)
                work.append(i)
        pending -= part
        groups.append({ids[i] for i in part})
    for zone, members in zones.items():
        if set(members) not in groups:
            raise ValueError(f"Check human walking links in {zone}, found "
                             f"{[sorted(g & set(members)) for g in groups if g.intersection(members)]}")
    return nlinks


def campaign_map(name, compiled, lit):
    if not re.fullmatch(r"c27_[a-z0-9_]+", name):
        raise ValueError("Expected a City 27 map")
    build = json.loads((compiled / f"{name}.report.json").read_bytes())
    folder = lit / name
    bake = json.loads((folder / "lighting.json").read_bytes())
    current = Map(folder / "maps" / f"{name}.bsp")
    gi = folder / "maps/fpgi" / f"{name}.fpgi"
    if (build["quality"] != "final" or bake["map"] != name or build["sha256_bsp"] != bake["input"]
            or current.sha != bake["sha256_bsp"] or current.revision != bake["revision"]
            or current.revision != build["revision"] or bake["gi"]["sha256"] != sha(gi.read_bytes())):
        raise ValueError(f"Map and lighting build mismatch for {name}")
    for kind, ext in (("ldr", ".vtf"), ("hdr", ".hdr.vtf")):
        if current.verify(ext) != bake["captures"][kind]["textures"]:
            raise ValueError(f"Reflection table mismatch for {name}")
    meridian.check_fpgi(gi, current.path)
    run = bake["gi"]["run"]
    if not re.fullmatch(r"[\w-]+", run):
        raise ValueError("Bad GI run name")
    graph = folder / run / "hl2rpm/maps/graphs" / f"{name}.ain"
    links = check_graph(graph.read_bytes(), build["revision"], build["nodes"], build["node_zones"])
    print(f"{name} rev {current.revision} with {build['nodes']} nodes and {links} links")
    payload = {Path("maps") / current.path.name: current.path, Path("maps/fpgi") / gi.name: gi,
               Path("maps/graphs") / graph.name: graph}
    if "timed" in bake:
        payload.update(meridian.checked_timed(folder, current.path, gi))
    return payload


def check_routes(maps, catalog):
    """Validate actual cell blocks, including both sides of each playable door."""
    world = atlas()
    current = kv.parse(catalog).block("Meridian")
    if not current or current.get("version") != "1" or current.get("hu_per_m") != str(world["hu_per_m"]):
        raise ValueError("Wrong Meridian catalog or coordinate scale")
    missing = set(MAPS) - maps
    if missing:
        raise ValueError(f"Missing story layers for {sorted(missing)}")
    by_name = {c["map"]: c for c in world["cells"].values()}
    for name in sorted(maps):
        cell = by_name.get(name)
        blocks = [c for c in current.blocks() if c.name.lower() == name]
        if not cell or len(blocks) != 1:
            raise ValueError(f"Missing or ambiguous cell for {name}")
        actual = blocks[0]
        for key, wanted in zip(("x", "y"), cell["origin"]):
            if actual.get(key) != str(wanted):
                raise ValueError(f"Wrong {key} origin for {name}")
        links = [c for c in actual.blocks() if c.name.lower() == "links"]
        if len(links) != 1:
            raise ValueError(f"Missing or ambiguous links for {name}")
        tables = [c for c in actual.blocks() if c.name.lower() == "departures"]
        routes = [e for e in world["links"].values() if e["kind"] == "ride"
                  and world["cells"][e["a"]]["map"] == name]
        if len(tables) != int(bool(routes)):
            raise ValueError(f"Missing or unexpected departure table for {name}")
        if routes:
            rows = list(tables[0].blocks())
            if (sorted(r.name for r in rows) != sorted(e["landmark"] for e in routes)
                    or list(tables[0].values())):
                raise ValueError(f"Wrong services for {name}")
            for e in routes:
                row = next(r for r in rows if r.name == e["landmark"])
                dx, dy = (b-a for a, b in zip(e["at"], e["arrive"]))
                times = ("interval", "first") if "interval" in e else ("departure",)
                fields = [(k, str(e[k])) for k in ("ticket", *times, "minutes")]
                fields.extend([("dx", str(dx)), ("dy", str(dy))])
                if list(row.blocks()) or sorted((r.name, r.value) for r in row.values()) != sorted(fields):
                    raise ValueError(f"Stale service {row.name} on {name}")
        # Include an outdoor street when both of its banks ship. Future
        # streets can stay reserved in the geographic catalogue, but may
        # never replace either direction of an existing walking route.
        streets = {r["landmark"] for r in cell["links"]
                   if r["id"].startswith("t") and r["to"] in maps}
        expected = sorted((r["landmark"], r["to"]) for r in cell["links"]
                          if r["id"].startswith("d_") or r["landmark"] in streets)
        found = sorted((r.name, r.value) for r in links[0].values()
                       if r.name.lower().startswith("rpm_d_") or r.name.lower() in streets)
        if found != expected or any(target not in maps for _, target in expected):
            raise ValueError(f"Stale or incomplete route links for {name}")


def collect(stage, story, compiled, lit):
    menu = Path("materials/vgui/hl2rpm/menu")
    fixed = [menu / f for f in ("wall.vmt", "transfer_echo.vmt", "transfer_echo.vtf")]
    fixed.extend(Path("bin/x64") / n for n in meridian.DLLS)
    fixed.extend(Path(f) for f in ("materials/hl2rpm/weather/meridian_noise.vtf",
                                   "scripts/meridian_cells.txt", "scripts/hl2rpm_pbr.txt",
                                   "resource/hl2rpm_russian.txt",
                                   "resource/hl2rpm_english.txt", "shaders/fxc/hl2rpm_postfx_ps30.vcs"))
    files = {f: stage / f for f in fixed}
    for f in (stage / "shaders/fxc").glob("*.vcs"):
        files[f.relative_to(stage)] = f
    for mask in ("scripts/**/*.txt", "sound/**/*.wav", "scenes/**/*.vcd"):
        found = [f for f in story.glob(mask) if f.is_file()]
        if not found:
            raise ValueError(f"Missing story input {mask}")
        for f in found:
            key = f.relative_to(story)
            if key in files:
                raise ValueError(f"Conflicting story input {key}")
            files[key] = f
    newgame = (story / "scripts/rpg/newgame.txt").read_text(encoding="utf-8-sig")
    if not re.search(r'"map"\s+"c27_station"', newgame) or not re.search(r'"create"\s+"1"', newgame):
        raise ValueError("Export the West Station campaign with character creation enabled")
    data = (story / "scripts/rpg/rpg.txt").read_text(encoding="utf-8-sig")
    for section in ("traits", "perks"):
        if not re.search(rf'"{section}"\s*\{{\s*"[^"]+"\s*\{{', data):
            raise ValueError(f"Missing character {section}")
    cells = files[Path("scripts/meridian_cells.txt")].read_text(encoding="utf-8-sig")
    maps = {p.stem for p in (story / "scripts/world").glob("c27_*.txt")}
    check_routes(maps, cells)
    for name in sorted(maps):
        files.update(campaign_map(name, compiled, lit))
    check_crossings({k: files[Path("maps") / (k+".bsp")] for k in maps}, atlas())
    files[Path("cfg/meridian_960m.cfg")] = meridian.HERE / "meridian_960m.cfg"
    return files


def menu_startup(contents):
    # The installed chapterbackgrounds.txt maps both chapters to an absent
    # default.bsp. Relocation opens its VGUI menu without a background map.
    return b"".join(line for line in contents.splitlines(keepends=True)
                    if line.strip().lower() != b"startupmenu")


def preview_profile(contents, renderers):
    """Use local HDR probes and the dominant wet plane in the baked campaign."""
    modes = set(renderers)
    if modes != {"deferred"}:
        return contents
    updated, count = re.subn(rb"(?m)^r_deferred_pcc[ \t]+1(?=[ \t]*(?:\r?$|//))",
                             b"r_deferred_pcc 2", contents)
    if count != 1:
        raise ValueError("Expected a single BSP probe setting in the base profile")
    # City-27 has a measured budget for the extra view. Keep the base
    # benchmark profile intact for stock maps and partial bakes.
    updated, count = re.subn(rb"(?m)^r_weather_puddle_planar[ \t]+0(?=[ \t]*(?:\r?$|//))",
                             b"r_weather_puddle_planar 1", updated)
    if count > 1:
        raise ValueError("Duplicate planar reflection settings")
    return updated


def stage_floor_tiles(mod, sdk, folder):
    """Refresh only existing converter output. Never infer ownership from a filename.

    Rebuild the old roughness from the same local source and with the same
    compressor. A different source texture, custom pack or hand edit must
    survive publication. Bind the expected predecessor to the preview so
    a later edit in the live mod also prevents replacement.
    """
    directory = Path("materials/pbr/tile")
    targets = sorted(p for p in (mod / directory).glob("tilefloor*_mrao.vtf")
                     if re.fullmatch(r"tilefloor\d{3}[a-z]?_mrao\.vtf", p.name, re.ASCII))
    if not targets:
        return {}
    import pbr_convert as pbr
    assets = pbr.AssetSource(str(mod), "", str(sdk.parent))
    fs = GameFS(mod, sdk)
    files, previous = {}, []
    folder.mkdir(parents=True)
    try:
        for installed in targets:
            stem = installed.stem.removesuffix("_mrao")
            texture = f"tile/{stem}"
            original = pbr.find_source_vtf_bytes(texture, assets)[0] or fs.read(f"materials/{texture}.vtf")
            if not original:
                print(f"Preserving {installed.name}, no local source")
                continue
            rgba = pbr.decode_vtf_bytes(original, 1024)[0]
            expected = folder / ("previous_" + installed.name)
            updated = folder / installed.name
            for old, path in ((True, expected), (False, updated)):
                packed = pbr.delight_and_generate_pbr(rgba, texture, legacy_floor=old)[1]
                pbr.write_vtf(path, packed, is_srgb=False, with_alpha=False)
            digest = sha(expected.read_bytes())
            if sha(installed.read_bytes()) not in (digest, sha(updated.read_bytes())):
                print(f"Preserving custom floor texture {installed.name}")
                continue
            key = directory / installed.name
            previous.append(f"{digest}  {key.as_posix()}\n")
            files[key] = updated
    finally:
        for kind, source in fs.sources:
            if kind == "vpk":
                source.close()
    if previous:
        policy = folder / "managed.sha256"
        policy.write_text("".join(previous), encoding="ascii", newline="\n")
        files[directory / policy.name] = policy
    return files


def stage_dialogue(files, folder):
    """Give mixed takes stable names until their actual data changes.

    Source may reuse both the head samples and the size from sound.cache
    when a replacement uses the same path. Preserve the Creation Kit's
    canonical source paths and the scene IDs referenced by scripts/saves.
    """
    result = dict(files)
    renamed = {}
    for wave, source in files.items():
        if wave.match("scenes/dialogs/c27_*/*/*.vcd"):
            expected = Path("sound") / wave.relative_to("scenes").with_suffix(".wav")
            if expected not in files:
                raise ValueError(f"Missing dialogue take for {wave}")
        if not wave.match("sound/dialogs/c27_*/*/*.wav"):
            continue
        relative = wave.relative_to("sound")
        scene = Path("scenes") / relative.with_suffix(".vcd")
        if scene not in files:
            raise ValueError(f"No speaker scene for {wave}")
        take = wave.with_name(f"{wave.stem}_{sha(source.read_bytes())[:16]}.wav")
        if take in result:
            raise ValueError(f"Ambiguous dialogue audio {take}")
        # The display name and the param of a Creation Kit speak event
        # contain the same WAV. Reject a stale or mismatched export.
        before = relative.as_posix().replace("/", "\\")
        after = take.relative_to("sound").as_posix().replace("/", "\\")
        text = files[scene].read_text(encoding="utf-8")
        event = re.compile(r'(?im)^([ \t]*event[ \t]+speak[ \t]+)"[^"]+"'
                           r'(\s*\{[^{}]*?^\s*param[ \t]+)"([^"]+)"')
        matches = list(event.finditer(text))
        if len(matches) != 1 or matches[0][3].replace("/", "\\").lower() != before.lower():
            raise ValueError(f"Wrong speaker audio for {scene}")
        text = event.sub(lambda m: f'{m[1]}"{after}"{m[2]}"{after}"', text)
        target = folder / scene
        target.parent.mkdir(parents=True, exist_ok=True)
        target.write_text(text, encoding="utf-8", newline="\n")
        result[scene] = target
        result[take] = result.pop(wave)
        renamed[relative.as_posix()] = take.relative_to("sound").as_posix()

    # Ambient speech has a second consumer: if the scene cannot be
    # played, the NPC uses the raw sound on its own. Keep the editor
    # input intact, and update that path in the release copy as well.
    def fallback(match):
        cue = match[2].replace("\\", "/")
        if cue not in renamed:
            raise ValueError(f"Missing fallback dialogue take for {cue}")
        return f'{match[1]}"{renamed[cue]}"'

    reference = re.compile(r'(?im)^([ \t]*"sound(?:_\w+)?"[ \t]+)"(dialogs[/\\][^"\n]+\.wav)"')
    for script, source in files.items():
        if script.match("scripts/npcs/c27_*.txt"):
            text, count = reference.subn(fallback, source.read_text(encoding="utf-8"))
            if count:
                target = folder / script
                target.parent.mkdir(parents=True, exist_ok=True)
                target.write_text(text, encoding="utf-8", newline="\n")
                result[script] = target
    return result


def compile_citizen_motion(sdk, mod, folder):
    """The shared civilian wrappers belong to the complete campaign, never a BSP."""
    anims = Path(__file__).resolve().parents[1] / "anims"
    sys.path.insert(0, str(anims))
    import parcel_release
    python = os.environ.get("CITY27_BLENDER_PYTHON") or sys.executable
    # Build outside the live mod. Resolve game files in a separate interpreter
    # so cached rigs from other SDK mounts cannot enter the new animation set.
    subprocess.run([python, str(Path(parcel_release.__file__).with_name("build_parcel.py")),
                    "--mod", str(mod), "--sdk", str(sdk), "--out", str(folder)], check=True)
    game = folder / "hl2rpm"
    policy = folder / parcel_release.POLICY
    files = {Path(name): game / name for name in parcel_release.ASSETS}
    files[Path(parcel_release.POLICY)] = policy
    return files


def compile_pickups(sdk, mod, folder):
    """A portable item can be dropped outside its source map's pakfile."""
    game = folder / "hl2rpm"
    game.mkdir(parents=True)
    (game / "gameinfo.txt").write_text(meridian.mount_game(mod), encoding="utf-8")
    mess_tin.build(folder / "tin", game, sdk / "bin/x64", dict(os.environ, VPROJECT=str(game)))
    tailor_case.build(folder / "case", game, sdk / "bin/x64", dict(os.environ, VPROJECT=str(game)))
    return {Path(rel): game / rel for rel in (*mess_tin.FILES, *tailor_case.FILES)}


def assemble(mod, sdk, stage, story, compiled, lit, out):
    if out.exists():
        raise FileExistsError(f"Use a new preview folder, existing saves are kept in {out}")
    if any(out.resolve().is_relative_to(root.resolve()) for root in (sdk, mod, stage, story, compiled, lit)):
        raise ValueError("Keep the preview outside the input directories")
    if not (sdk / "hl2_win64.exe").is_file():
        raise FileNotFoundError(sdk / "hl2_win64.exe")
    files = collect(stage, story, compiled, lit)
    fs = GameFS(mod, sdk)
    try:
        count = check_gestures(story, fs)
        print(f"Verified {count} scene and task gestures")
    finally:
        for kind, source in fs.sources:
            if kind == "vpk":
                source.close()
    # collect() has already verified the hashes of each slot, BSP and grid.
    probes = [json.loads((lit / key.stem / "lighting.json").read_bytes()).get("timed", {}).get("renderer")
              for key in files if key.parent == Path("maps") and key.suffix == ".bsp"]
    files.update(meridian.bootstrap_files(mod))
    for rel in ("cfg/valve.rc", "cfg/skill_manifest.cfg", "cfg/skill.cfg", "cfg/skill_episodic.cfg"):
        if Path(rel) not in files:
            raise FileNotFoundError(f"Missing startup file in mod or Mapbase: {rel}")
    out.parent.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory(dir=out.parent) as tmp:
        files.update(compile_pickups(sdk, mod, Path(tmp)/"objects"))
        files.update(compile_citizen_motion(sdk, mod, Path(tmp)/"citizens"))
        files.update(stage_floor_tiles(mod, sdk, Path(tmp) / "tiles"))
        files = stage_dialogue(files, Path(tmp) / "voices")
        candidate = Path(tmp) / "preview"
        game = candidate / "hl2rpm"
        for folder in ("save", "cfg", "screenshots"):
            (game / folder).mkdir(parents=True)
        for key, source in files.items():
            dst = game / key
            dst.parent.mkdir(parents=True, exist_ok=True)
            expected = source.read_bytes()
            if key.match("sound/dialogs/c27_*/*/*.wav") and not key.stem.endswith("_" + sha(expected)[:16]):
                raise ValueError(f"Dialogue take changed during staging: {key}")
            if key == Path("cfg/valve.rc"):
                expected = menu_startup(expected)
                dst.write_bytes(expected)
            elif key == Path("cfg/meridian_960m.cfg"):
                expected = preview_profile(expected, probes)
                dst.write_bytes(expected)
            else:
                shutil.copy2(source, dst)
            if sha(dst.read_bytes()) != sha(expected):
                raise IOError(dst)
        (game / "gameinfo.txt").write_text(meridian.mount_game(mod), encoding="utf-8")
        cfg = game / "cfg"
        (cfg / "chapter1.cfg").write_text("map c27_station\n", encoding="ascii")
        # Start with local controls only. The installed config may contain
        # hardware overrides, secrets or console commands from a test run.
        controls = mod / "cfg/config.cfg"
        keys = []
        if controls.is_file():
            keys = [line for line in controls.read_bytes().splitlines() if line.lower().startswith(b"bind ")]
        initial = b"\r\n".join(keys) + b"\r\n" + (cfg / "meridian_960m.cfg").read_bytes()
        (cfg / "config.cfg").write_bytes(initial + b"\r\ncl_cloud_settings 0\r\ncl_rpm_language 2\r\n")
        # MOD_WRITE is local. Save manifests identify only managed content.
        manifest = sorted([*files, Path("cfg/chapter1.cfg"), Path("gameinfo.txt")])
        with (candidate / "content.sha256").open("w", encoding="utf-8") as stream:
            for key in manifest:
                stream.write(f"{sha((game/key).read_bytes())}  hl2rpm/{key.as_posix()}\n")
        launcher = r'''@echo off
setlocal DisableDelayedExpansion
set "SDK=@@SDK@@"
if not exist "%SDK%\hl2_win64.exe" goto missing
if not exist "%~dp0hl2rpm\maps\c27_station.bsp" goto missing
tasklist /fi "imagename eq hl2_win64.exe" /nh | find /i "hl2_win64.exe" >nul
if not errorlevel 1 goto busy
pushd "%SDK%" || goto missing
start "" "%SDK%\hl2_win64.exe" -game "%~dp0hl2rpm" -novid -insecure -condebug +cl_cloud_settings 0 +sv_lan 1 +r_deferred 1 +r_forwardplus 0 +cl_rpm_language 2 %*
popd
exit /b 0
:busy
echo A Source game is already running.
pause
exit /b 1
:missing
echo Check the preview directory and Source SDK Base 2013 Multiplayer.
pause
exit /b 1
'''
        (candidate / "Play_City27.bat").write_text(launcher.replace("@@SDK@@", str(sdk).replace("%", "%%")),
                                                   encoding="utf-8", newline="\r\n")
        candidate.rename(out)
    print(f"Local preview {out} with {len(manifest)} verified files")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    for option, hint in (("mod", "Installed hl2rpm root"), ("sdk", "Source SDK Base 2013 Multiplayer root"),
                         ("stage", "Staged renderer, scripts and UI"), ("story", "Cast export's hl2rpm folder"),
                         ("compiled", "Full map build with reports"), ("lit", "light_campaign output"),
                         ("out", "New directory for the standalone playthrough")):
        parser.add_argument("--" + option, required=True, type=Path, help=hint)
    assemble(**{key: path.resolve() for key, path in vars(parser.parse_args()).items()})
