"""Export a campaign map and run Valve's 64-bit BSP toolchain."""
from __future__ import annotations

import argparse
from pathlib import Path
import hashlib
import json
import os
import re
import subprocess
import time

import foundry
import wayside
import rail_sock
import washline
import tram412
import file_press
import shift_case
from luggage import left_luggage
from west import inspect_shed, western_station
from landing import landing_c
from pump import pumping_station
from nine import canal_nine
from square import STEP, station_square
from dispatch import dispatch
from chemist import chemist
from wash import wash_house
from gasworks import gasworks
from east_road import east_road


LOCAL_PROPS = (rail_sock, washline, tram412, file_press, shift_case)
MAPS = {"c27_station": western_station, "c27_luggage": left_luggage,
        "c27_square": station_square, "c27_nine": canal_nine,
        "c27_pump": pumping_station, "c27_landing": landing_c,
        "c27_dispatch": dispatch, "c27_chemist": chemist,
        "c27_wash": wash_house, "c27_industrial": gasworks,
        "c27_road": east_road}


def check(stage, stdout):
    errors = []
    for s in stdout.splitlines():
        if re.search(r"(?i)\*+\s*leaked|^error[!: ]|^fatal|brush \d+.*(?:degenerate|no visible|no volume|outside)|"
                     r"\b[1-9]\d* degenerate faces|material .*not found|couldn.t find material|missing material|can't load .*mdl|"
                     r"areaportal leak\b|areaportal brush doesn.t touch two areas|"
                     r"empty brush|^findportal|^portalflow.*error|too many (?:t-junction|planes|brushes)|"
                     r"static prop .*outside|model .*must be used on|is not allowed to be used as a static prop", s):
            errors.append(s.strip())
    if errors:
        raise RuntimeError(stage + " failed\n" + "\n".join(errors[:30]))


def bsp_assets(path):
    """Read the v20 pak lump even if other lumps follow the zip."""
    import io
    import struct
    import zipfile
    with path.open("rb") as src:
        src.seek(8 + 40*16)
        start, length = struct.unpack("<ii", src.read(8))
        if start <= 0 or length <= 0:
            raise ValueError(f"{path.name}: missing pak lump")
        src.seek(start)
        return zipfile.ZipFile(io.BytesIO(src.read(length)))


def check_prop_lighting(pak, static_count, quality):
    """Guard the actual data consumed by the runtime, after BSPZIP."""
    import struct
    layers = ("hdr", "ldr") if quality == "final" else ("hdr",)
    for layer in layers:
        prefix = "sp_hdr_" if layer == "hdr" else "sp_"
        for index in range(static_count):
            key = f"{prefix}{index}.vhv"
            try:
                data = pak.read(key)
            except KeyError as e:
                raise ValueError(f"Missing {key}. Check VRAD -StaticPropLighting and remove -fast.") from e
            # public/materialsystem/hardwareverts.h, x64 PC. A valid
            # stream can be completely black. Check structure, not hue.
            size = len(data)
            if size < 40:
                raise ValueError(f"Truncated {key}")
            version, _, _, stride, count, meshes = struct.unpack_from("<6I", data)
            start = 40 + 28*meshes
            if version != 2 or not stride or not count or not meshes or start + stride*count > size:
                raise ValueError(f"Invalid vertex lighting header in {key}")
            total = 0
            for i in range(meshes):
                _, n, p = struct.unpack_from("<3I", data, 40 + i*28)
                if n and (p < start or p + stride*n > size):
                    raise ValueError(f"Invalid vertex lighting range in {key} mesh {i}")
                total += n
            if total != count:
                raise ValueError(f"Invalid vertex count in {key}")
    return {layer: static_count for layer in layers}


def pack_local(bsp, report, bindir, game, env):
    """Include only the campaign artwork and models used here."""
    files = {rel: game / rel for rel in foundry.files(foundry.used(report))}
    files.update({rel: game / rel for rel in wayside.surfaces(report)})
    # Both client and server append this map's soundscape file to their
    # shared index. Bundle the script, never copy mounted game audio.
    soundscapes = Path(__file__).resolve().parent / "soundscapes" / (bsp.stem+".txt")
    if soundscapes.is_file():
        files[f"scripts/soundscapes_{bsp.stem}.txt"] = soundscapes
    for prop in LOCAL_PROPS:
        if prop.MODEL+".mdl" in report["models"]:
            files.update({rel: game / rel for rel in prop.FILES})
    for name in report["materials"]:
        if not name.startswith("city27/rail/"):
            continue
        if not re.fullmatch(r"city27/rail/[a-z0-9_]+", name):
            raise ValueError(name)
        for ext in ("vmt", "vtf"):
            src = f"materials/{name}.{ext}"
            if not (game / src).is_file():
                raise FileNotFoundError(f"Missing {src}. Run signshop.py --game on this staging mod.")
            files[src] = game / src
    if not files:
        return
    manifest = bsp.with_suffix(".pack.txt")
    manifest.write_text("".join(f"{key}\n{path}\n" for key, path in sorted(files.items())),
                        encoding="mbcs" if os.name == "nt" else "utf8")
    tmp = bsp.with_suffix(".packed.bsp")
    log = bsp.with_suffix(".bspzip.txt")
    with log.open("wb") as sink:
        subprocess.run([str(bindir / "bspzip.exe"), "-addlist", str(bsp), str(manifest), str(tmp)],
                       cwd=bindir, env=env, stdout=sink, stderr=subprocess.STDOUT, check=True)
    # BSP v20. BSPZIP can exit successfully after skipping a bad filename.
    with bsp_assets(tmp) as pak:
        for key, path in files.items():
            if pak.read(key) != path.read_bytes():
                raise ValueError(f"Packing failed for {key}")
    tmp.replace(bsp)
    report["packed"] = sorted(files)


def light_options(quality, castings, displacements=0, static_count=0):
    if quality == "draft":
        # Default VRAD shadows from solid proxy volumes turn the entire
        # fanlight, door and gable black behind the open metalwork.
        # VRAD -fast leaves a black last row and column of luxels on
        # each displacement, even where two level, sunlit tiles meet.
        flags = ["-hdr", "-bounce", "2"]
        # On this branch -fast also skips all static prop lighting,
        # even with -StaticPropLighting. Pitched roofs then leave the
        # shaded side of trains almost black in both renderers.
        if castings or static_count:
            flags += ["-StaticPropPolys", "-StaticPropLighting"]
        elif not displacements:
            flags += ["-fast"]
        return flags
    return ["-both", "-bounce", "6", "-StaticPropLighting", "-StaticPropPolys",
            "-textureshadows", "-final"]


def compile_map(key, folder, sdk, game, quality, threads):
    folder.mkdir(parents=True, exist_ok=True)
    vmf = (folder / key).with_suffix(".vmf")
    bsp = vmf.with_suffix(".bsp")
    start = time.monotonic()
    report = MAPS[key]().write(vmf)
    print(key, {k: v for k, v in report.items() if isinstance(v, int)}, flush=True)
    report["sha256_vmf"] = hashlib.sha256(vmf.read_bytes()).hexdigest()
    report["quality"] = quality
    report["times"] = {}
    record = vmf.with_suffix(".report.json")
    record.write_text(json.dumps(report, indent=2), encoding="utf-8")
    if quality == "source":
        return
    if not game or not (game / "gameinfo.txt").is_file():
        raise ValueError("Choose the staging game directory with gameinfo.txt")
    if not sdk:
        raise ValueError("Provide the path to Source SDK Base 2013 Multiplayer")
    binpath = sdk / "bin/x64"
    env = dict(os.environ, VPROJECT=str(game))
    castings = foundry.used(report)
    wayside.install(report, game)
    foundry.build(folder / "west_castings", game, binpath, env, castings)
    for prop in LOCAL_PROPS:
        if prop.MODEL+".mdl" in report["models"]:
            prop.build(folder / Path(prop.MODEL).name, game, binpath, env)
    for tool, flags in (
        ("vbsp", []),
        ("vvis", ["-fast"] if quality == "draft" else []),
        ("vrad", light_options(quality, castings, report["displacements"], report["static"])),
    ):
        exe = binpath / (tool + ".exe")
        if not exe.is_file():
            raise FileNotFoundError(exe)
        if "-game" not in flags:
            flags += ["-game", str(game)]
        cmd = [str(exe), "-threads", str(threads), *flags, str(vmf if tool == "vbsp" else bsp)]
        log = vmf.with_suffix("." + tool + ".txt")
        tic = time.monotonic()
        with log.open("wb") as sink:
            result = subprocess.run(cmd, env=env, cwd=binpath, stdout=sink, stderr=subprocess.STDOUT)
        content = log.read_bytes().decode("utf-8", "replace")
        report["times"][tool] = round(time.monotonic()-tic, 2)
        print(tool, report["times"][tool], "seconds", log, flush=True)
        if result.returncode:
            raise RuntimeError(f"{tool} returned {result.returncode}\n{content[-1600:]}")
        check(tool, content)
        if not bsp.exists() or bsp.stat().st_mtime_ns < vmf.stat().st_mtime_ns:
            raise RuntimeError("No current BSP")
        if tool == "vbsp" and not vmf.with_suffix(".prt").is_file():
            raise RuntimeError("No portals. Check the pointfile before running visibility.")
        if tool == "vbsp":
            # Show where clipping collapsed a polygon while we still have
            # the source face IDs. VRAD only gives a count after baking.
            from surface_check import Map, slivers
            compiled = Map(bsp)
            collapsed = slivers(compiled.faces())
            if collapsed:
                raise RuntimeError(f"{key}: {len(collapsed)} collapsed windings. Check brush joints: {collapsed[:8]}")
            if key == "c27_station":
                report["shed_closure"] = inspect_shed(compiled)
            if key == "c27_landing":
                from canteen_view import inspect_canteen
                report["canteen_visibility"] = inspect_canteen(compiled)
            if "apron" in castings:
                report["booking_hall_visibility"] = foundry.inspect_arcade(compiled, STEP)
    if "apron" in castings:
        report["frontage_hdr"] = foundry.inspect_frontage(bsp, STEP)
    pack_local(bsp, report, binpath, game, env)
    if report["static"]:
        with bsp_assets(bsp) as pak:
            report["static_lighting"] = check_prop_lighting(pak, report["static"], quality)
    report["sha256_bsp"] = hashlib.sha256(bsp.read_bytes()).hexdigest()
    record.write_text(json.dumps(report, indent=2), encoding="utf-8")
    print(f"{bsp.name}  {bsp.stat().st_size/1048576:.1f} MiB  {time.monotonic()-start:.1f} s")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("maps", nargs="+", choices=sorted(MAPS))
    parser.add_argument("--output", type=Path, required=True)
    parser.add_argument("--game", type=Path, help="Local staging game directory")
    parser.add_argument("--sdk", type=Path, help="Source SDK Base 2013 Multiplayer")
    parser.add_argument("--quality", choices=("source", "draft", "final"), default="draft")
    parser.add_argument("--threads", type=int, choices=range(1, 33), default=4)
    args = parser.parse_args()
    for key in args.maps:
        compile_map(key, args.output.resolve(), args.sdk.resolve() if args.sdk else None,
                    args.game.resolve() if args.game else None, args.quality, args.threads)


if __name__ == "__main__":
    main()
