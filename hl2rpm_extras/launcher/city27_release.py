#!/usr/bin/env python3
"""Promote one verified stage_campaign package to the installed Steam sourcemod."""
from __future__ import annotations

import argparse
import hashlib
from pathlib import Path
import re
import stat
import struct
import sys

import meridian_deploy as deploy

TOOLS = Path(__file__).resolve().parents[1] / "tools"
sys.path[:0] = [str(TOOLS / "perf"), str(TOOLS / "dialog_editor"), str(TOOLS / "anims")]
import parcel_release
from meridian import check_fpgi, mount_game
from dlgedit import kv
from dlgedit.world.vpk import VPK

# Map order is immaterial. A missing district, even one not used by the first
# quest, must fail before the installation is touched.
DISTRICTS = "station square luggage landing chemist dispatch industrial nine pump road wash".split()
BASE = {"particles/hl2rpm_weather.pcf": "2b68c0e7f3a796403349d58f240437b3ea3468728f56eb73bc798ed76003935f"}
KEEP = {"gameinfo.txt", "cfg/autoexec.cfg"}
REQUIRED = {
    "cfg/chapter1.cfg", "cfg/valve.rc", "cfg/skill.cfg", "cfg/skill_manifest.cfg",
    "cfg/skill_episodic.cfg", "scripts/hl2rpm_pbr.txt", "scripts/world/factions.txt",
    *(f"bin/x64/{dll}.dll" for dll in deploy.DLLS),
    *(name for name in deploy.FIXED if name.startswith(("materials/", "scripts/", "resource/", "cfg/"))),
    *(f"scripts/rpg/{name}.txt" for name in ("items", "events", "newgame", "quests", "rpg", "terminals")),
    *(f"models/city27/mess_tin.{suffix}" for suffix in ("mdl", "vvd", "dx90.vtx", "phy")),
    *(f"materials/models/city27/mess_tin.{suffix}" for suffix in ("vmt", "vtf")),
    *(f"sound/city27/west/{name}.wav" for name in ("arrival", "bell", "hold", "line", "work")),
    *(f"sound/hl2rpm/ui/{name}.wav" for name in ("area_discovered", "quest_completed_or_good_karma",
                                                 "quest_started", "relations_ruined_or_bad_karma")),
}
FLOOR_TILE = re.compile(r"materials/pbr/tile/tilefloor[0-9]{3}[a-z]?_mrao\.vtf")
TILE_POLICY = "materials/pbr/tile/managed.sha256"
ASSET = re.compile(
    r"shaders/fxc/[A-Za-z0-9_]+\.vcs|maps/c27_\w+\.bsp|maps/fpgi/c27_\w+\.fpgi|maps/graphs/c27_\w+\.ain|"
    r"materials/maps/c27_\w+/fplus_tod/c-?\d+_-?\d+_-?\d+_t[0-4]\.vtf|"
    r"scripts/(?:dialogs|npcs|world)/c27_\w+\.txt|scenes/dialogs/c27_\w+/english/(?:\d+|returning|bark_\w+)\.vcd|"
    r"sound/dialogs/c27_\w+/english/(?:\d+|returning|bark_\w+)_[a-f0-9]{16}\.wav|"
    r"models/city27/\w+\.(?:mdl|vvd|dx90\.vtx|phy)|materials/models/city27/\w+\.(?:vtf|vmt)|"
    r"sound/city27/\w+/\w+\.wav", re.ASCII)
MANIFEST = re.compile(r"([a-f0-9]{64})  hl2rpm/(.+)")


def regular(root: Path, name: str) -> Path:
    # Only called with allowlisted names. Reject file links, folder junctions
    # and broken reparse points even when they resolve within the mod.
    dst = root / name
    for item in (dst, *dst.parents):
        try:
            info = item.lstat()
        except FileNotFoundError:
            continue
        if stat.S_ISLNK(info.st_mode) or getattr(info, "st_file_attributes", 0) & stat.FILE_ATTRIBUTE_REPARSE_POINT:
            raise ValueError(f"Linked asset or directory: {item}")
        if item == dst and not stat.S_ISREG(info.st_mode):
            raise ValueError(f"Not a regular file: {item}")
        if item == root:
            break
    return dst


def asset(root: Path, name: str) -> Path:
    if (name not in REQUIRED and name not in parcel_release.ASSETS
            and not ASSET.fullmatch(name) and not FLOOR_TILE.fullmatch(name)):
        raise ValueError(f"Not a deployable City 27 asset: {name!r}")
    return regular(root, name)


def shaders():
    # Include every program shipped by build_meridian, including legacy
    # programs not recompiled on an incremental build.
    directory = TOOLS.parents[1] / "materialsystem/stdshaders/shaders/fxc"
    names = {"shaders/fxc/" + path.name for path in directory.glob("*.vcs")}
    if "shaders/fxc/hl2rpm_taa_ps30.vcs" not in names:
        raise ValueError("Run the installer from the matching SDK checkout")
    return names


def read_package(package: Path, expected: str) -> dict[str, str]:
    manifest = regular(package, "content.sha256").read_bytes()
    if hashlib.sha256(manifest).hexdigest() != expected.lower():
        raise ValueError("Manifest differs from the playtested release")
    files, seen = {}, set()
    for line in manifest.decode("utf-8-sig").splitlines():
        match = MANIFEST.fullmatch(line)
        if not match or match[2].lower() in seen:
            raise ValueError(f"Malformed or duplicate manifest entry: {line!r}")
        sha, name = match.groups()
        seen.add(name.lower())
        if name not in KEEP and name not in (TILE_POLICY, parcel_release.POLICY):
            asset(package / "hl2rpm", name)
        files[name] = sha
    required = REQUIRED | KEEP | shaders() | {f"maps/c27_{n}.bsp" for n in DISTRICTS}
    missing = required - files.keys()
    if missing:
        raise ValueError("Incomplete campaign: " + ", ".join(sorted(missing)[:10]))
    return files


def previous_tiles(stage: Path, files: dict[str, str]) -> dict[str, str]:
    """The test manifest authenticates this list, but it is not game content."""
    names = {name for name in files if FLOOR_TILE.fullmatch(name)}
    if not names and TILE_POLICY not in files:
        return {}
    if not names or TILE_POLICY not in files:
        raise ValueError("Missing floor texture or predecessor list")
    raw = regular(stage, TILE_POLICY).read_bytes()
    if hashlib.sha256(raw).hexdigest() != files[TILE_POLICY]:
        raise ValueError("Floor texture predecessor list changed")
    previous = {}
    for line in raw.decode("ascii").splitlines():
        digest, _, name = line.partition("  ")
        if name not in names or name in previous or not re.fullmatch("[0-9a-f]{64}", digest):
            raise ValueError("Invalid floor texture predecessor")
        previous[name] = digest
    if names != previous.keys():
        raise ValueError("Incomplete floor texture predecessor list")
    return previous


def check_container(stage: Path, files: dict[str, str], model: str):
    """Physical story props are loose so their state can outlive a district."""
    stem = model.removesuffix(".mdl")
    if not re.fullmatch(r"models/city27/[a-z0-9_]+\.mdl", model):
        raise ValueError(f"Invalid container path {model}")
    parts = {stem + s for s in (".mdl", ".vvd", ".dx90.vtx", ".phy")}
    material = f"materials/{stem}.vmt"
    missing = (parts | {material}) - files.keys()
    if missing:
        raise ValueError(f"Missing container files {sorted(missing)}")
    mdl = (stage / model).read_bytes()
    if len(mdl) < 240 or mdl[:4] != b"IDST" or struct.unpack_from("<I", mdl, 76)[0] != len(mdl):
        raise ValueError(f"Invalid container MDL {model}")
    checksum, = struct.unpack_from("<I", mdl, 8)
    for ext, pos in ((".vvd", 8), (".dx90.vtx", 16), (".phy", 12)):
        with (stage / (stem + ext)).open("rb") as stream:
            data = stream.read(20)
        if (len(data) < 20 or struct.unpack_from("<I", data, pos)[0] != checksum
                or ext == ".vvd" and data[:4] != b"IDSV"
                or ext == ".phy" and not struct.unpack_from("<I", data, 8)[0]):
            raise ValueError(f"Mismatched container {stem}{ext}")
    # Local mstudioseqdesc_t records on the TF2 branch. The script events
    # live on the sequences, so a rigid fallback would also lose the sound.
    count, offset = struct.unpack_from("<II", mdl, 188)
    if offset + count * 212 > len(mdl):
        raise ValueError(f"Truncated sequences in {model}")
    seq = set()
    for i in range(count):
        record = offset + i * 212
        start = record + struct.unpack_from("<i", mdl, record + 4)[0]
        if not 0 <= start < len(mdl):
            raise ValueError(f"Bad sequence name in {model}")
        seq.add(mdl[start:start+64].split(b"\0", 1)[0])
    if not {b"loot_open", b"loot_close"} <= seq:
        raise ValueError(f"Missing lid movement on {model}")
    surface = kv.parse_file(stage / material).block("VertexLitGeneric")
    if not surface or not surface.get("$basetexture"):
        raise ValueError(f"Missing container material on {model}")
    for field in ("$basetexture", "$bumpmap"):
        texture = surface.get(field)
        if texture and f"materials/{texture}.vtf" not in files:
            raise ValueError(f"Missing container texture {texture}")


def check_world_refs(stage: Path, files: dict[str, str], name: str, actors: set[str]):
    layer = kv.parse_file(stage / f"scripts/world/{name}.txt").block("World")
    refs = layer.block("refs") if layer else None
    if refs is None:
        raise ValueError(f"Missing world references on {name}")
    for ref in refs.blocks():
        if ref.get("type") == "npc" and ref.get("npc") not in actors:
            raise ValueError(f"Missing NPC {ref.get('npc')} on {name} at ref {ref.name}")
        if ref.get("type") == "container":
            model = ref.get("model", "").replace("\\", "/").lower()
            if model.startswith("models/city27/"):
                check_container(stage, files, model)


def check_content(stage: Path, files: dict[str, str]):
    profile = (stage / "scripts/rpg/newgame.txt").read_text(encoding="utf-8-sig")
    if (not re.search(r'"map"\s+"c27_station"', profile)
            or not re.search(r'"create"\s+"1"', profile)
            or (stage / "cfg/chapter1.cfg").read_bytes().strip() != b"map c27_station"):
        raise ValueError("Unexpected campaign start")
    maps = [Path(n).stem for n in files if n.endswith(".bsp")]
    for name in maps:
        bsp = stage / f"maps/{name}.bsp"
        fpgi, graph = f"maps/fpgi/{name}.fpgi", f"maps/graphs/{name}.ain"
        if not {graph, fpgi, f"scripts/world/{name}.txt"}.issubset(files):
            raise ValueError(f"Missing map companions: {name}")
        check_fpgi(stage / fpgi, bsp)
        with bsp.open("rb") as stream:
            stream.seek(8 + 64 * 16)
            revision, = struct.unpack("<i", stream.read(4))
        with (stage / graph).open("rb") as stream:
            version, rev, nodes = struct.unpack("<iii", stream.read(12))
        if (version, rev) != (37, revision) or nodes <= 0:
            raise ValueError(f"Incorrect nodegraph for {name}")
        probes = {n[:-5] for n in files if n.startswith(f"materials/maps/{name}/fplus_tod/")}
        if not probes or any(f"{prefix}{i}.vtf" not in files for prefix in probes for i in range(5)):
            raise ValueError(f"Incomplete reflection time set: {name}")

    scenes = [n for n in files if n.endswith(".vcd")]
    waves, ambient = set(), {}
    actors = {Path(n).stem for n in files if n.startswith("scripts/npcs/")}
    for name in maps:
        check_world_refs(stage, files, name, actors)
    scripts = {a: kv.parse_file(stage / f"scripts/npcs/{a}.txt").block("NPC") for a in actors}
    speakers = set()
    for actor, npc in scripts.items():
        if not npc or npc.get("targetname") != actor:
            raise ValueError(f"Invalid actor definition: {actor}")
        if npc.get("silent_role") == "1":
            if npc.get("stock_speech") != "none" or npc.block("barks") or npc.get("bark_sets"):
                raise ValueError(f"Conflicting silent role: {actor}")
        else:
            speakers.add(actor)
    if not speakers or speakers != {Path(n).stem for n in files if n.startswith("scripts/dialogs/")}:
        raise ValueError("Missing NPC or dialogue definitions")
    for scene in scenes:
        event = (stage / scene).read_text(encoding="utf-8-sig").replace("\\", "/")
        params = re.findall(r'^\s*param\s+"(dialogs/[^"]+\.wav)"', event, re.M)
        actor = scene.split("/")[2]
        if len(params) != 1 or actor not in speakers:
            raise ValueError(f"Missing actor or voice: {scene}")
        sound = "sound/" + params[0]
        if (sound not in files or sound != "sound/" + scene[7:-4] + "_" + files[sound][:16] + ".wav"):
            raise ValueError(f"Incorrect voice take: {scene}")
        waves.add(sound)
        if Path(scene).stem.startswith("bark_"):
            ambient[scene[:-4]] = params[0]
    for actor in speakers:
        barks = scripts[actor].block("barks")
        for bark in barks.blocks() if barks else ():
            cue = bark.get("choreo", "").replace("\\", "/")
            if not cue:
                continue
            if (cue != f"scenes/dialogs/{actor}/english/bark_{bark.name}" or
                    ambient.pop(cue, None) != bark.get("sound", "").replace("\\", "/")):
                raise ValueError(f"Incorrect ambient voice: {actor}/{bark.name}")
    if ambient:
        raise ValueError("Unreferenced ambient scene: " + min(ambient))
    if (not scenes or waves != {n for n in files if n.startswith("sound/dialogs/")}
            or speakers != {n.split("/")[2] for n in scenes}):
        raise ValueError("Unpaired voices or scenes")
    print(f"Checked {len(maps)} districts, {len(actors)} actors, {len(speakers)} speakers and {len(scenes)} spoken lines")


def check_custom(mod: Path, names):
    custom = mod / "custom"
    if not custom.exists():
        return
    watched = {name.lower() for name in names} | {"cfg/config.cfg"}
    for entry in custom.iterdir():
        if entry.is_dir():
            # Targeted lookups avoid walking unrelated high-resolution add-ons.
            collisions = {name for name in watched if (entry / name).exists()}
        elif entry.suffix.lower() == ".vpk":
            chunk = re.fullmatch(r"(.+)_\d{3}", entry.stem)
            if chunk and entry.with_name(chunk[1] + "_dir.vpk").is_file():
                continue
            vpk = VPK(str(entry))
            try:
                collisions = watched.intersection(vpk.names())
            finally:
                vpk.close()
        else:
            continue
        if collisions:
            raise ValueError(f"{entry} overrides {sorted(collisions)[:6]}")


def check_mounts(stage: Path, mod: Path, files):
    for name, expected in BASE.items():
        if deploy.fingerprint(regular(mod, name)) != expected:
            raise ValueError(f"Required base asset missing or changed: {name}")
    for name in KEEP:
        if deploy.digest(regular(stage, name)) != files[name]:
            raise ValueError(f"Damaged preview file: {name}")
    # Preview gameinfo has absolute fallbacks and its own write root. Installing
    # it into the fallback directory would mount the same mod twice.
    if mount_game(mod) != (stage / "gameinfo.txt").read_text(encoding="utf-8-sig"):
        raise ValueError("Preview was built for different mounts. Regenerate it for this mod.")
    if deploy.fingerprint(regular(mod, "cfg/autoexec.cfg")) != files["cfg/autoexec.cfg"]:
        print("Preserving a local autoexec.cfg that differs from the playtest")
    mounted = parcel_release.MOUNT if parcel_release.POLICY in files else set()
    check_custom(mod, files.keys() | BASE.keys() | mounted)


def release(package: Path, expected: str, mod: Path, backup: Path | None = None, apply=False):
    files = read_package(package, expected)
    stage = package / "hl2rpm"
    check_mounts(stage, mod, files)
    check_content(stage, files)
    previous = previous_tiles(stage, files)
    previous.update(parcel_release.check(stage, mod, files, regular))
    runtime = {k: v for k, v in files.items() if k not in KEEP and k not in (TILE_POLICY, parcel_release.POLICY)}
    if backup is None:
        if apply:
            raise ValueError("Missing backup directory")
        bad = [k for k, v in runtime.items() if deploy.fingerprint(asset(mod, k)) != v]
        if bad:
            raise ValueError(f"{len(bad)} installed files differ: {bad[:8]}")
        print(f"{len(runtime)} installed files match release {expected}")
        return

    if backup.is_relative_to(package) or (package / "hl2rpm").is_symlink():
        raise ValueError("Keep package, installed mod and backup separate")
    startup = asset(mod, "cfg/valve.rc").read_bytes().splitlines(keepends=True)
    wanted = b"".join(line for line in startup if line.strip().lower() != b"startupmenu")
    if (stage / "cfg/valve.rc").read_bytes() != wanted:
        raise ValueError("Would change custom valve.rc commands. Restage first.")
    chapter = asset(mod, "cfg/chapter1.cfg")
    if chapter.exists() and chapter.read_bytes().strip().lower() not in (b"map gm_c17map", b"map c27_station"):
        raise ValueError("Unexpected custom chapter1.cfg. Nothing was overwritten.")
    # Publish the entry point last. Source and destination hashes are checked
    # again during the transaction, with automatic guarded rollback on failure.
    for name in ("cfg/valve.rc", "cfg/chapter1.cfg"):
        runtime[name] = runtime.pop(name)
    def post_check():
        check_mounts(stage, mod, files)
        parcel_release.check(stage, mod, files, regular)

    return deploy.install_manifest(stage, mod, backup, runtime, apply, path=asset, previous=previous,
                                   post_check=post_check)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("action", choices=("install", "verify", "restore"))
    parser.add_argument("--mod", required=True, type=Path)
    parser.add_argument("--package", type=Path)
    parser.add_argument("--sha256", help="Expected SHA-256 of the approved content.sha256")
    parser.add_argument("--backup", type=Path, help="Fresh rollback directory outside the mod")
    parser.add_argument("--apply", action="store_true", help="Install or restore. Otherwise only validate.")
    args = parser.parse_args()
    mod = args.mod.resolve()
    backup = args.backup.resolve() if args.backup else None
    if args.action != "verify" and not backup:
        parser.error("install and restore require --backup")
    if args.action == "restore":
        deploy.restore(backup, mod, args.apply, path=asset)
    else:
        if not args.package or not args.sha256:
            parser.error("install and verify require --package and --sha256")
        if args.action == "verify" and (backup or args.apply):
            parser.error("verify needs neither --backup nor --apply")
        release(args.package.resolve(), args.sha256, mod, backup, args.apply)


if __name__ == "__main__":
    try:
        main()
    except (OSError, ValueError, RuntimeError, struct.error) as error:
        sys.exit(f"City 27: {error}")
