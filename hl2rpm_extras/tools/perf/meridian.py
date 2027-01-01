#!/usr/bin/env python3
"""Benchmark an installed HL2RPM build or bake a map's time-of-day lighting.

Each run is a separate Source mod with its own writable directories. Leave it
in place to inspect logs, configs and captures. No extra Python packages.
"""
from __future__ import annotations

import argparse
import csv
import hashlib
import json
import math
import os
import re
import shutil
import struct
import subprocess
import sys
import time
from datetime import datetime
from pathlib import Path

from frames import read_capture, summarize

HERE = Path(__file__).resolve().parent
HEADER = struct.Struct("<4I6f5i4I")
BSP_HEADER = 8 + 64 * 16 + 4
COLUMNS = "step frames seconds fps p50_ms p95_ms p99_ms worst_ms over60".split()
DLLS = ("client.dll", "server.dll", "game_shader_dx9.dll")
# Test folders can inherit older loose content through the mod search path.
# Pin these dependencies when available and compare them like shader binaries.
RENDER_INPUTS = ("scripts/hl2rpm_pbr.txt", "materials/hl2rpm/weather/meridian_noise.vtf")
MODES = ("forward", "forwardplus", "deferred", "960m", "native")


def renderer_files(game: Path, manifest: Path | None = None) -> dict[str, str]:
    """Fingerprint actual files in the sandbox, before launching the engine."""
    files = [game / "bin/x64" / name for name in DLLS]
    files.extend(sorted((game / "shaders/fxc").glob("*.vcs")))
    files.extend(game / rel for rel in RENDER_INPUTS if (game / rel).is_file())
    actual = {}
    for file in files:
        with file.open("rb") as stream:
            digest = hashlib.sha256()
            while block := stream.read(1024 * 1024):
                digest.update(block)
        actual[file.relative_to(game).as_posix()] = digest.hexdigest()

    if manifest is not None:
        # Never resolve paths supplied by a manifest. The sandbox contains
        # a fixed set of tables, textures, DLLs and shader bytecode.
        expected = json.loads(manifest.read_text(encoding="utf-8"))
        if not isinstance(expected, dict):
            raise ValueError("Expected a renderer.json or files.json object")
        for name in DLLS:
            if "bin/x64/" + name not in expected:
                raise ValueError(f"Missing {name} in {manifest}")
        programs = [k for k in expected if k.startswith("shaders/fxc/") and k.endswith(".vcs")]
        if not programs:
            raise ValueError(f"No shader bytecode specified in {manifest}")
        # Manifests from older tests may only have DLLs and .vcs files.
        inputs = [rel for rel in RENDER_INPUTS if rel in expected]
        for name in [*inputs, *programs, *("bin/x64/" + name for name in DLLS)]:
            if name not in actual or expected[name] != actual[name]:
                raise ValueError(f"Missing or stale renderer file {name} compared with {manifest}")
    return actual


def story_language(source: Path, profile: str) -> str:
    """Mirror a preview's explicit language before world creation. Never run its config."""
    cfg = source / "cfg/config.cfg"
    if not cfg.is_file() or re.search(r"(?im)^[ \t]*cl_rpm_language[ \t]", profile):
        return ""
    values = re.findall(r'(?im)^[ \t]*cl_rpm_language[ \t]+(?:"([012])"|([012]))[ \t]*$',
                        cfg.read_text(encoding="utf-8-sig", errors="replace"))
    return f"cl_rpm_language {''.join(values[-1])}\n" if values else ""


def story_audio(source: Path, voices: bool) -> dict[str, Path]:
    """Map sounds can play without opening a conversation. Keep them in every story tour."""
    audio = {}
    for path in sorted((source / "sound/city27").glob("*/*.wav")):
        if path.is_file() and re.fullmatch(r"[\w-]+/[\w-]+\.wav", path.relative_to(source / "sound/city27").as_posix()):
            audio[path.relative_to(source).as_posix()] = path
    if voices:
        # A packaged take carries a digest in its filename. The scene still
        # has the author's original ID, which is also the savegame reference.
        scenes = sorted((source / "scenes/dialogs").glob("c27_*/*/*.vcd"))
        if not scenes:
            raise ValueError("No City 27 dialogue scenes in --story")
        for scene in scenes:
            rel = scene.relative_to(source / "scenes").as_posix()
            script = scene.read_text(encoding="utf-8-sig").replace("\\", "/")
            takes = re.findall(r'(?im)^\s*event\s+speak\s+"([^"]+)"', script)
            base = re.escape(rel[:-4])
            if len(takes) != 1 or not re.fullmatch(base + r"(?:_[0-9a-f]{16})?\.wav", takes[0]):
                raise ValueError(f"Unexpected dialogue take in {rel}")
            key = "sound/" + takes[0]
            if not (source / key).is_file():
                raise ValueError(f"Missing dialogue take {key}")
            audio["scenes/" + rel] = scene
            audio[key] = source / key
    return audio


def stage_story(source: Path, game: Path, name: str, *, voices: bool = False) -> dict[str, str]:
    """Include exported actors and quest state in an otherwise isolated tour."""
    required = {"rpg/rpg.txt", "rpg/events.txt", "world/factions.txt", f"world/{name}.txt"}
    root = source / "scripts"
    tables = {}
    for folder in ("dialogs", "npcs", "rpg", "world"):
        for path in sorted((root / folder).glob("*.txt")):
            if path.is_file() and re.fullmatch(r"[a-zA-Z0-9_-]+\.txt", path.name):
                tables[f"{folder}/{path.name}"] = path
    if missing := required - tables.keys():
        raise ValueError(f"Missing story tables in {root}: {', '.join(sorted(missing))}")
    files = {"scripts/" + rel: path for rel, path in tables.items()}
    files.update(story_audio(source, voices))
    copied = {}
    for rel, path in files.items():
        dest = game / rel
        dest.parent.mkdir(parents=True, exist_ok=True)
        shutil.copy2(path, dest)
        copied[rel] = hashlib.sha256(dest.read_bytes()).hexdigest()
    return copied


def check_output_size(log: str, info: dict) -> None:
    """In a window mat_info reports the desktop mode, even at a smaller resolution."""
    desktop = re.findall(r"Display mode\s*:\s*(\d+)\s*x\s*(\d+)", log)
    if desktop:
        info["display"] = list(map(int, desktop[-1]))
    sizes = re.findall(r"\[tour-aa\] step=\d+ samples=\d+ quality=\d+ back=(\d+)x(\d+)", log)
    requested = [info["width"], info["height"]]
    for w, h in sizes:
        if [int(w), int(h)] != requested:
            raise RuntimeError(f"Got {w}x{h} backbuffer during the tour instead of requested dimensions")
        info["backbuffer"] = requested
    if "backbuffer" not in info:
        print("Window size unverified. This build only reports the display mode.", file=sys.stderr)


def check_tour_commands(log: str, route: str) -> None:
    """Do not compare two captures if the game ignored a renderer switch."""
    requested = set()
    crew = 0
    for line in route.splitlines():
        if line.lstrip().startswith(("//", "#")) or "|" not in line:
            continue
        for part in line.split("|", 1)[1].split(";"):
            words = part.strip().lower().split()
            if re.fullmatch(r"script\s+aaCrew\(\)", part.strip()):
                crew += 1
            if words and words[0].startswith(("r_deferred", "r_hl2rpm_", "r_csm_", "r_weather_", "cl_weather_", "rpm_lab_pair")):
                requested.add(words[0])
    if crew:
        poses = [line.strip() for line in log.splitlines()
                 if line.strip().startswith(("Pose probe ", "Pose sequence "))]
        if (len(poses) != crew * 5 or len(set(poses)) != 1
                or not re.fullmatch(r"Pose probe cheer1 index [0-9]+", poses[0])):
            raise RuntimeError(f"Expected {crew * 5} matching pose probes, got {poses!r}")
    unknown = set(re.findall(r'(?im)^\s*Unknown command:\s*"?(\w+)', log.lower()))
    failures = sorted(requested & unknown)
    if failures:
        raise RuntimeError("Renderer commands missing in the tested build: " + ", ".join(failures))


def check_fpgi(cache: Path, bsp: Path) -> dict:
    """Check the same bounds and map identity as the x64 client before export."""
    with cache.open("rb") as stream:
        data = stream.read(HEADER.size)
    if len(data) != HEADER.size:
        raise ValueError(f"Short probe header in {cache}")
    fields = HEADER.unpack(data)
    magic, version, size, tag = fields[:4]
    if (magic, version) != (0x49475046, 1):
        raise ValueError("Unsupported FPGI format")
    dim = fields[10:13]
    slots, valid = fields[13:15]
    n = math.prod(dim)
    if slots != 8 or any(not 1 <= d <= limit for d, limit in zip(dim, (48, 48, 16))):
        raise ValueError(f"Invalid grid {dim}, {slots} slots")
    if not 1 <= valid <= n or cache.stat().st_size != HEADER.size + n * (16 + 24 * (1 + slots)):
        raise ValueError("Missing probes or incomplete lighting data")
    for a, b in zip(fields[4:7], fields[7:10]):
        if not math.isfinite(a) or not math.isfinite(b) or b - a < 1.0:
            raise ValueError("Invalid grid bounds")
    with bsp.open("rb") as stream:
        header = stream.read(BSP_HEADER)
    if len(header) != BSP_HEADER or not header.startswith(b"VBSP") or size != bsp.stat().st_size:
        raise ValueError(f"Wrong or missing BSP for {cache.name}")
    h = 2166136261
    for i in (*header, size):
        h = ((h ^ i) * 16777619) & 0xffffffff
    if h != tag:
        raise ValueError(f"Stale lighting for {bsp.name}")
    return dict(map=bsp.stem, bsp=str(bsp), cache=str(cache), grid=dim, slots=slots,
                valid=valid, total=n, bsp_tag=f"{tag:08x}")


def bootstrap_files(mod: Path) -> dict[Path, Path]:
    # The engine only executes startup and difficulty scripts from MOD.
    # Match the order of the mod's loose roots, including Mapbase overrides.
    roots = (mod, mod.parent / "mapbase_episodic", mod.parent / "mapbase_hl2",
             mod.parent / "mapbase_shared/shared_misc")
    result = {}
    for name in ("valve.rc", "autoexec.cfg", "joystick.cfg",
                 "skill_manifest.cfg", "skill_episodic.cfg", "skill.cfg"):
        rel = Path("cfg") / name
        source = next((root / rel for root in roots if (root / rel).is_file()), None)
        if source:
            result[rel] = source
    return result


def mount_game(mod: Path) -> str:
    # The RPG save manager enumerates and opens files using MOD, including
    # Continue and quickload. Mount other roots for assets only. Preserve
    # MOD and MOD_WRITE on the local preview directory.
    txt = (mod / "gameinfo.txt").read_text(encoding="utf-8-sig")
    def expand(m):
        return '"' + Path(os.path.normpath(mod / m[1])).as_posix() + '"'
    txt = re.sub(r'"\|gameinfo_path\|(\.\./[^"]+|testmaps|custom/\*)"', expand, txt, flags=re.I)
    txt = re.sub(r'(?im)^([ \t]*)game\+mod(?=\+addon\b|[ \t])', r'\1game', txt)
    main = f'\n\t\t\tgame\t"{mod.as_posix()}"'
    txt, n = re.subn(r'(?im)^\s*gamebin\s+"\|gameinfo_path\|bin"\s*$', lambda m: m[0].rstrip() + main, txt)
    local = re.findall(r'(?im)^[ \t]*([\w+]+)[ \t]+"([^"]+)"', txt)
    owners = [(group.lower().split("+"), root.lower()) for group, root in local if "mod" in group.lower().split("+")]
    if (n != 1 or len(owners) != 1 or owners[0][1] != "|gameinfo_path|."
            or not {"game", "mod_write", "default_write_path"}.issubset(owners[0][0])):
        raise ValueError("Unexpected gameinfo.txt layout")
    return txt


def find_map(name: str, stage: Path, gameinfo: str) -> Path:
    prefixes = [stage, *(Path(s) for s in re.findall(r'(?im)^\s*game[\w+]*\s+"([^"|]+)"', gameinfo))]
    for p in prefixes:
        if p.is_absolute() and (p / "maps" / (name + ".bsp")).is_file():
            return p / "maps" / (name + ".bsp")
    raise FileNotFoundError(f"No loose BSP for {name}. Specify its full path with --bsp.")


def profile(mode: str, settings: Path | None, scale: float | None = None) -> str:
    lines = settings.read_text(encoding="utf-8-sig").splitlines() if settings else []
    if mode in ("960m", "native"):
        lines.extend((HERE / "meridian_960m.cfg").read_text(encoding="utf-8").splitlines())
        if mode == "native":
            lines.append("r_hl2rpm_renderscale 1")
    if scale is not None:
        if mode.startswith("forward") or not 0.5 <= scale <= 1.0:
            raise ValueError("--scale requires Deferred and a ratio in [0.5, 1.0]")
        lines.append(f"r_hl2rpm_renderscale {scale:.5f}")
    lines.extend([f"r_deferred {int(mode not in ('forward', 'forwardplus'))}",
                  f"r_forwardplus {int(mode == 'forwardplus')}", "mat_vsync 0", "fps_max 0"])
    return "\n".join(lines) + "\n"


def temporal_route(route: str, mode: str, scale: float | None, width: int, height: int,
                   fov: int, name: str, capture_movie: bool, *, reference: bool = False) -> str:
    """The temporal fixture measures fixed-step frames, never performance."""
    if not capture_movie or name != "ep2_outland_07" or mode not in ("960m", "native"):
        raise ValueError("Temporal test needs a Deferred image tour of ep2_outland_07")
    if (width, height, fov) != (1280, 720, 90) or scale is not None:
        raise ValueError("Use --width 1280 --height 720 --fov 90 and select scale via --mode")
    if reference:
        if mode != "native" or route.count("r_deferred_aa 0;") != 1:
            raise ValueError("The pose reference requires raw frames at native resolution")
        return route
    if route.count("r_deferred_aa 4;") != 1:
        raise ValueError("Missing temporal AA setup")
    return route.replace("r_deferred_aa 4;", "r_deferred_aa 3;") if mode == "native" else route


def steps(tour: str) -> list[tuple[str, str]]:
    rows = []
    for line in tour.splitlines():
        line = line.strip()
        if not line or line.startswith(("//", "#")) or "|" not in line:
            continue
        if len(line.encode("utf-8")) > 1020:
            raise ValueError("A tour command exceeds Source's 1024 byte line buffer")
        flags, command = line.split("|", 1)
        rows.append((flags, command))
    return rows


def tour_scripts(route: str) -> list[str]:
    """Stage bundled probes even when a tour is copied for an experiment."""
    files = set()
    for _, commands in steps(route):
        for command in commands.split(";"):
            match = re.fullmatch(r'script_execute\s+("?)(meridian_temporal|meridian_wire)(?:\.nut)?\1',
                                 command.strip(), re.I)
            if match:
                files.add(match[2].lower() + ".nut")
    return sorted(files)


def prepare_route(route: str, capture: bool, timing_only: bool, seconds: int, gpu=False,
                  passes=False) -> str:
    if passes and gpu:
        raise ValueError("Choose either GPU periods or GPU pass markers")
    rows = steps(route)
    first = next((i for i, (flags, _) in enumerate(rows) if "shot" in flags.lower()), None)
    if first is None:
        raise ValueError("The tour needs at least one shot step")
    if timing_only or capture:
        marker = f"r_hl2rpm_gpuprof {2 if passes else 3 if gpu else 0}"
        # GPU query waits and JPEG writes can both perturb the distribution.
        for i, (flags, cmd) in enumerate(rows):
            cmd = re.sub(r"(?i)\br_hl2rpm_gpuprof\s+\d+", marker, cmd)
            if i == 0:
                cmd = marker + "; " + cmd
            rows[i] = flags, cmd
    if capture:
        if (len(rows) - first)*(seconds + .5) > 298:
            raise ValueError("Use a shorter route for a frame capture (maximum 300 seconds)")
        if any(re.search(r"(?i)\brpm_record_frames\b", cmd) for _, cmd in rows):
            raise ValueError("The tour already contains rpm_record_frames")
        flags, cmd = rows[first]
        rows[first] = flags, "rpm_record_frames 300; " + cmd
    text = "".join(f"{flags}|{cmd}\n" for flags, cmd in rows)
    steps(text)  # check lengths after inserting commands
    return text


def parse_metrics(text: str, tour: str) -> list[dict]:
    rows = steps(tour)
    expected = [i for i, (flags, _) in enumerate(rows) if "shot" in flags.lower()]
    result = []
    # condebug may flush an outstanding "echo" immediately ahead of a
    # Msg record, occasionally even on the same line.
    for match in re.finditer(r"\[tour-times\] [^\r\n\[]+", text):
        line = match.group(0)
        raw = dict(re.findall(r"(\w+)=([.\d]+)(?=\s|$)", line))
        if any(k not in raw for k in COLUMNS):
            raise ValueError(f"Incomplete tour metric {line}")
        values = {k: (float(raw[k]) if "." in raw[k] else int(raw[k])) for k in COLUMNS}
        step = values["step"]
        if (not isinstance(step, int) or len(result) >= len(expected) or step != expected[len(result)]
                or min(values["frames"], values["seconds"], values["fps"]) <= 0
                or not 0 <= values["over60"] <= values["frames"]
                or not 0 <= values["p50_ms"] <= values["p95_ms"] <= values["p99_ms"] <= values["worst_ms"]):
            raise ValueError(f"Inconsistent tour metric {line}")
        label = re.search(r"echo\s+BENCH_(\w+)", rows[step][1], re.I)
        values["label"] = label[1] if label else f"step{step}"
        values["over60_pct"] = round(100 * values["over60"] / values["frames"], 3)
        result.append(values)
    if not expected or len(result) != len(expected):
        raise RuntimeError(f"Only {len(result)}/{len(expected)} steps in console.log")
    return result


def read_lightmaps(game: Path) -> dict:
    """Measure BSP page dimensions from the engine's own level-exit dump."""
    pages = []
    for file in game.glob("lightmap-page-*.pfm"):
        match = re.fullmatch(r"lightmap-page-(\d+)\.pfm", file.name)
        if not match:
            continue
        with file.open("rb") as stream:
            magic = stream.readline(128).strip()
            w, h = map(int, stream.readline(128).split())
            scale = float(stream.readline(128))
            # RGB PFM has three float32 channels. Actual D3D9 storage
            # depends on HDR and the driver. Report texel count only.
            if (magic != b"PF" or min(w, h) < 1 or not math.isfinite(scale) or scale == 0
                    or stream.tell() + w * h * 12 != file.stat().st_size):
                raise ValueError(f"Invalid Source lightmap page: {file.name}")
        pages.append(dict(page=int(match[1]), file=file.name, width=w, height=h))
    if not pages:
        raise RuntimeError("No lightmap pages. Check mat_lightmap_pfms and whether the map has VRAD lighting.")
    pages.sort(key=lambda page: page["page"])
    return dict(count=len(pages), texels=sum(p['width'] * p['height'] for p in pages), pages=pages)


def read_separate(path: Path) -> dict:
    """Resident materials routed outside the opaque G-buffer. Not pixel counts."""
    flags = ("translucent", "additive", "selfillum", "alpha_test", "decal", "model", "proxy")
    counts = dict.fromkeys(flags, 0)
    shaders = {}
    with path.open(encoding="utf-8-sig", errors="replace", newline="") as f:
        table = csv.DictReader(f, delimiter="\t", quoting=csv.QUOTE_NONE)
        expected = ["material", "shader", "group", "base", "envmap", *flags]
        if table.fieldnames != expected:
            raise ValueError(f"Invalid separate-pass header in {path}")
        for row in table:
            if (not row["material"] or not row["shader"] or None in row or None in row.values()
                    or any(row[k] not in ("0", "1") for k in flags)):
                raise ValueError(f"Bad separate-pass material row {table.line_num} in {path}")
            family = row["shader"].lower()
            shaders[family] = shaders.get(family, 0) + 1
            for k in flags:
                counts[k] += int(row[k])
    return dict(materials=sum(shaders.values()), shaders=shaders, **counts)


def read_materials(path: Path, log: str) -> dict:
    """Count actual inputs of loaded opaque deferred materials, not disk assets."""
    with path.open(encoding="utf-8-sig", errors="replace", newline="") as f:
        rows = list(csv.DictReader(f, delimiter="\t", quoting=csv.QUOTE_NONE))
    groups = dict.fromkeys(("mrao", "phong", "multiblend", "scalar"), 0)
    for row in rows:
        if (not row.get("material") or row.get("workflow") not in groups or None in row
                or None in row.values() or bool(row["mrao"] or row.get("mrao2")) != (row["workflow"] == "mrao")):
            raise ValueError(f"Bad material row in {path}")
        if row.get("mrao2") and not row.get("base2"):
            raise ValueError(f"Orphan second PBR layer in {path}")
        # Older exports used -1 for model materials, which cannot form puddles.
        if row.get("no_puddle") == "-1" and row.get("shader", "").upper() == "DEFERRED_MODEL":
            row["no_puddle"] = "1"
        if row.get("no_puddle", "0") not in ("0", "1", "2", "3"):
            raise ValueError(f"Invalid puddle mask in {path}")
        if row.get("glass_mask", "0") not in ("0", "1", "2", "3", "4", "5"):
            raise ValueError(f"Invalid glass mask in {path}")
        if row.get("legacy_metal", "0") not in ("0", "1"):
            raise ValueError(f"Invalid legacy metal flag in {path}")
        coating = float(row.get("coating", 0))
        if not 0 <= coating <= 1 or (coating and (row.get("shader", "").upper() != "DEFERRED_MODEL"
                                                  or not row["mrao"])):
            raise ValueError(f"Invalid finish on {row['material']} in {path}")
        if row.get("daylight", "0") not in ("0", "1"):
            raise ValueError(f"Invalid daylight flag in {path}")
        if row.get("daylight") == "1" and row.get("selfillum") != "1":
            raise ValueError(f"Daylight pane requires self-illumination in {path}")
        groups[row["workflow"]] += 1
    records = re.findall(r"\[pbr-summary\] enabled=(\d+) surfaces=(\d+) MRAO=(\d+)", log)
    if not records or not rows or tuple(map(int, records[-1][1:])) != (len(rows), groups["mrao"]):
        raise RuntimeError(f"Material export does not match console summary: {path}")
    probes = re.findall(r"Synced (\d+) env_cubemap probes \((\d+) have baked ToD cubemaps", log)
    selection = re.findall(r"\[deferred\] PCC mode=(-?\d+), probe=(-?\d+)/(\d+), source=([^,\r\n]+)", log)
    return dict(enabled=int(records[-1][0]), surfaces=len(rows), **groups,
                blends=sum(bool(r.get("base2")) for r in rows),
                packed_pairs=sum(bool(r["mrao"] and r.get("mrao2")) for r in rows),
                packed_second=sum(bool(r.get("mrao2")) for r in rows),
                **{k: sum(bool(r[k] or (r.get("base2") and r.get(k+"2"))) for r in rows)
                   for k in ("normal", "height", "hd")},
                coated=sum(float(r["coating"]) > 0 for r in rows) if "coating" in rows[0] else None,
                legacy_metal=sum(r["legacy_metal"] == "1" for r in rows) if "legacy_metal" in rows[0] else None,
                glass=sum(r["glass_mask"] != "0" for r in rows) if "glass_mask" in rows[0] else None,
                daylight=sum(r["daylight"] == "1" for r in rows) if "daylight" in rows[0] else None,
                cubemaps=int(probes[-1][0]) if probes else None,
                timed_cubemaps=int(probes[-1][1]) if probes else None,
                active=selection[-1][-1] if selection else None)


def collect_pass_peaks(log: str, rows: list[dict]) -> dict:
    """Associate each one-second peak with its submitted view when available."""
    samples = {r["gpu_sequence"]: r for r in rows if r.get("gpu_sequence")}
    peaks = {"gpu": [], "render": [], "view": []}
    for match in re.finditer(r"\[(gpu|render|view)-peak\] seq=(\d+) ms=(\d+\.\d+)([^\r\n]*)", log):
        kind, key, ms, line = match.groups()
        row = samples.get(int(key))
        if not row:
            continue  # map warm-up or shutdown outside this trace
        parts = {k: float(v) for k, v in re.findall(r"\| (\w+) (\d+\.\d+)", line)}
        peak = dict(sequence=int(key), frame=row["frame"], seconds=row["seconds"],
                    ms=float(ms), passes=parts)
        peaks[kind].append(peak)
    if not peaks["gpu"]:
        raise RuntimeError("No matched GPU pass markers in console.log and frame trace")
    for kind, items in peaks.items():
        items.sort(key=lambda p: p["ms"], reverse=True)
    return peaks


def collect_timeline(log: str, rows: list[dict], stats: list[dict]) -> list[dict]:
    """Locate stalls against actual dispatch frames, even if realtime was clamped."""
    import bisect
    cuts = [(int(i), int(f)) for i, f in re.findall(r"\[tour-cut\] step=(\d+) frame=(\d+)", log)]
    if not cuts:
        return []  # captures from an earlier client
    labels = {row["step"]: row["label"] for row in stats}
    keys = [r["frame"] for r in rows]
    segments = []
    if any(a >= b or af >= bf for (a, af), (b, bf) in zip(cuts, cuts[1:])):
        raise ValueError("Out-of-order cut markers")
    for j, (step, frame) in enumerate(cuts):
        start = bisect.bisect_right(keys, frame)
        end = bisect.bisect_right(keys, cuts[j+1][1]) if j+1 < len(cuts) else len(rows)
        if start == end:
            continue
        elapsed = rows[start-1]["seconds"] if start else 0
        samples = rows[start:end]
        stats_row = summarize(samples)
        stats_row["peak_after_cut"] = round(stats_row["worst"]["seconds"]-elapsed, 5)
        segments.append(dict(step=step, label=labels.get(step, f"setup{step}"),
                             cut_frame=frame, seconds_at_cut=elapsed, **stats_row))
    if sum(s["frames"] for s in segments) != len(rows):
        raise RuntimeError("Some frames were not included in the timeline")
    return segments


def timed_paths(bsp: Path):
    """Expected five HDR captures per BSP probe, independent of file names on disk."""
    with bsp.open("rb") as f:
        header = f.read(BSP_HEADER)
        if len(header) != BSP_HEADER or header[:4] != b"VBSP":
            raise ValueError(f"Not a Source BSP: {bsp}")
        offset, size, _, compressed = struct.unpack_from("<4I", header, 8 + 42*16)
        if not size or size % 16 or compressed or offset + size > bsp.stat().st_size:
            raise ValueError("Need uncompressed env_cubemap records")
        f.seek(offset)
        probes = list(struct.iter_unpack("<iii4x", f.read(size)))
    if len(set(probes)) != len(probes):
        raise ValueError(f"Duplicate probe positions in {bsp.name}")
    base = Path("materials/maps") / bsp.stem / "fplus_tod"
    return [base / f"c{x}_{y}_{z}_t{slot}.vtf" for x, y, z in probes for slot in range(5)]


def checked_timed(folder: Path, bsp: Path, gi: Path):
    """Read a lighting build. Copy only the files baked with this exact map and GI."""
    report = json.loads((folder / "lighting.json").read_bytes())
    if (report["map"] != bsp.stem or report["sha256_bsp"] != hashlib.sha256(bsp.read_bytes()).hexdigest()
            or report["gi"]["sha256"] != hashlib.sha256(gi.read_bytes()).hexdigest()):
        raise ValueError("Mismatched time-of-day reflections, GI or map")
    entries = report.get("timed", {}).get("textures", {})
    paths = timed_paths(bsp)
    if set(entries) != {p.as_posix() for p in paths}:
        raise ValueError(f"Incomplete time-of-day set for {bsp.stem}")
    for p in paths:
        data = (folder / p).read_bytes()
        if hashlib.sha256(data).hexdigest() != entries[p.as_posix()]["sha256"]:
            raise ValueError(f"Changed cubemap {p}")
    return {p: folder / p for p in paths}


def run(opts):
    mod = opts.mod.resolve()
    stage = (opts.stage or mod).resolve()
    sdk = (opts.sdk or mod.parents[1] / "common" / "Source SDK Base 2013 Multiplayer").resolve()
    exe = sdk / "hl2_win64.exe"
    mode, name = opts.mode, opts.map
    if not re.fullmatch(r"[A-Za-z0-9_-]{1,96}", name):
        raise ValueError("Use a map name without extension or directory")
    if opts.fpgi and (opts.bake or mode == "forward"):
        raise ValueError("Use --fpgi on Deferred or Forward+ tours")
    if opts.timed and (not opts.fpgi or opts.bake or mode.startswith("forward")):
        raise ValueError("Use --timed with --fpgi on a Deferred tour")
    if opts.story_voices and not opts.story:
        raise ValueError("--story-voices requires --story")
    if opts.story and opts.bake:
        raise ValueError("Do not include dynamic actors in a static lighting bake")
    if opts.bake and mode.startswith("forward"):
        raise ValueError("--bake needs Deferred")
    if not exe.is_file():
        raise FileNotFoundError(exe)
    mounts = mount_game(mod)
    bsp = opts.bsp.resolve() if opts.bsp else find_map(name, stage, mounts)
    if bsp.stem.lower() != name.lower() or bsp.suffix.lower() != ".bsp":
        raise ValueError(f"Expected {name}.bsp")
    if opts.tour and opts.bake:
        raise ValueError("Choose either a benchmark tour or a GI bake")
    if opts.bake:
        route = ("|sv_cheats 1; sv_weather_auto 0; sv_timecycle_set_speed 0; god; notarget; "
                 "r_deferred_bake_gi sync\n"
                 "shot|r_deferred_bake_gi status; echo BENCH_bake\n")
    else:
        route = (opts.tour or HERE / f"meridian_{name}.txt").read_text(encoding="utf-8-sig")
    if opts.gpu_periods or opts.profile_passes:
        opts.frames = True
    if opts.frames and opts.bake:
        raise ValueError("--frames is for benchmarks, not --bake")
    opts.timing_only |= opts.frames or opts.bake
    temporal = opts.tour and opts.tour.resolve() in (
        HERE / "meridian_temporal.txt", HERE / "meridian_temporal_pose.txt",
        HERE / "meridian_pose_reference.txt")
    paired = opts.tour and opts.tour.resolve() == HERE / "meridian_taa_probe.txt"
    if opts.probe_rain:
        if not paired:
            raise ValueError("--probe-rain needs --tour meridian_taa_probe.txt")
        from meridian_taa_probe import rain_route
        route = rain_route(route)
    if temporal or paired:
        route = temporal_route(route, mode, opts.scale, opts.width, opts.height, opts.fov, name,
                               not (opts.timing_only or opts.materials or opts.lightmaps),
                               reference=opts.tour.name == "meridian_pose_reference.txt")
    if paired:
        # The QA client captures FP16 surfaces directly. Skip screenshots
        # and never publish frame times affected by these readbacks.
        opts.timing_only = True
    route = prepare_route(route, opts.frames, opts.timing_only, opts.seconds, opts.gpu_periods, opts.profile_passes)
    if opts.materials:
        if opts.frames or opts.bake or mode.startswith("forward"):
            raise ValueError("--materials needs a separate Deferred tour without --frames or --bake")
        route += "|r_deferred_probe_info; r_deferred_material_export\n"
    cfg = profile(mode, opts.settings, opts.scale) + f"fov_desired {opts.fov}\n"
    if opts.story:
        cfg += story_language(opts.story, cfg)
    if opts.lightmaps:
        if opts.frames or opts.bake:
            raise ValueError("--lightmaps needs an image or timing tour without frame tracing")
        cfg += "sv_cheats 1\nmat_lightmap_pfms 1\n"
    if os.name == "nt":
        tasks = subprocess.check_output(["tasklist", "/fi", "imagename eq hl2_win64.exe", "/nh"])
        if b"hl2_win64.exe" in tasks.lower():
            raise RuntimeError("Close hl2_win64 before launching an isolated test")
    root = opts.out.resolve() / f"{datetime.now():%Y%m%d-%H%M%S-%f}_{name}_{mode}"
    game = root / "hl2rpm"
    if len(str(game)) > 165:
        raise ValueError("Choose a shorter output path for Source with --out")
    game.mkdir(parents=True)
    for path in ("cfg", "bin/x64", "screenshots", "maps/fpgi", "save"):
        (game / path).mkdir(parents=True)
    for rel, source in bootstrap_files(mod).items():
        shutil.copy2(source, game / rel)
    for dll in DLLS:
        shutil.copy2(stage / "bin/x64" / dll, game / "bin/x64" / dll)
    for folder, glob in (("shaders/fxc", "*.vcs"), ("resource", "hl2rpm_*.txt"),
                         ("scripts", "meridian_cells.txt"), ("scripts", "hl2rpm_pbr.txt"),
                         ("materials/vgui/hl2rpm/menu", "transfer_echo.v*"),
                         ("materials/vgui/hl2rpm/menu", "wall.vmt"),
                         ("materials/hl2rpm/weather", "meridian_noise.vtf")):
        for src in (stage / folder).glob(glob):
            (game / folder).mkdir(exist_ok=True, parents=True)
            shutil.copy2(src, game / folder / src.name)
    for rel in RENDER_INPUTS:
        if not (game / rel).is_file() and (mod / rel).is_file():
            (game / rel).parent.mkdir(exist_ok=True, parents=True)
            shutil.copy2(mod / rel, game / rel)
            print(f"Using installed renderer input {rel}", flush=True)
    manifest = opts.renderer_manifest
    if not manifest and opts.stage and (stage / "files.json").is_file():
        manifest = stage / "files.json"
    if opts.story:
        tables = stage_story(opts.story, game, name, voices=opts.story_voices)
        (root / "story.json").write_text(json.dumps(tables, indent=2, sort_keys=True), encoding="utf-8")
    renderer = renderer_files(game, manifest)
    (root / "renderer.json").write_text(json.dumps(renderer, indent=2, sort_keys=True), encoding="utf-8")
    local_map = bool(opts.bsp or (stage != mod and bsp.parent.parent == stage))
    if local_map:
        shutil.copy2(bsp, game / "maps" / bsp.name)
    cache = Path("maps/fpgi") / f"{name}.fpgi"
    supplied = opts.fpgi
    if not supplied and stage != mod and not opts.bake and not mode.startswith("forward") and (stage / cache).is_file():
        supplied = stage / cache
    if supplied:
        check_fpgi(supplied, bsp)
        shutil.copy2(supplied, game / cache)
    if opts.timed:
        for rel, file in checked_timed(opts.timed, bsp, supplied).items():
            (game / rel).parent.mkdir(exist_ok=True, parents=True)
            shutil.copy2(file, game / rel)
    (game / "gameinfo.txt").write_text(mounts, encoding="utf-8")
    for p in (root / "initial.cfg", game / "cfg/config.cfg"):
        p.write_text(cfg, encoding="utf-8")
    (game / "cfg/meridian.txt").write_text(route, encoding="utf-8")
    for script in tour_scripts(route):
        scripts = game / "scripts/vscripts"
        scripts.mkdir(exist_ok=True, parents=True)
        shutil.copy2(HERE / script, scripts)
    args = [str(exe), "-game", str(game), "-window", "-noborder", "-w", str(opts.width),
            "-h", str(opts.height), "-novid", "-nojoy", "-nomouse", "-insecure", "-nopause", "-condebug", "-conclearlog"]
    if local_map:
        # GAME also contains the installed campaign. Its newgame script can
        # pause the clock at character creation, breaking all five probe slots.
        # Keep generated map data and newgame.txt local to this run. --story,
        # --timed and --fpgi still stage their explicit inputs above.
        args.append("-meridianlocalmap")
    if mode.startswith("forward"):
        args.append("-nodeferred")
    options = dict(r_deferred=int(not mode.startswith("forward")), r_forwardplus=int(mode == "forwardplus"),
                   volume=0, mat_vsync=0, fps_max=0, engine_no_focus_sleep=0, fov_desired=opts.fov,
                   cl_cloud_settings=0, cl_rpm_fps=0, cl_localnetworkbackdoor=0,
                   cl_weather_tour_map=name, cl_weather_tour_script="meridian.txt",
                   cl_weather_tour_delay=1, cl_weather_tour_quit_delay=1, cl_weather_tour_step=opts.seconds,
                   cl_weather_tour_capture=int(not opts.timing_only), cl_weather_tour_trace=int(opts.frames))
    if opts.scale is not None:
        options["r_hl2rpm_renderscale"] = f"{opts.scale:.5f}"
    if opts.hdr_level is not None:
        # config.cfg can be superseded by the game's hardware defaults.
        # Apply before the first BSP load, without saving video settings.
        options["mat_hdr_level"] = opts.hdr_level
    for key, value in options.items():
        args.extend(["+" + key, str(value)])
    (root / "args.json").write_text(json.dumps(args, ensure_ascii=False, indent=2), encoding="utf-8")
    print(root, flush=True)
    start = time.monotonic()
    code = subprocess.run(args, cwd=sdk, timeout=opts.timeout).returncode
    duration = time.monotonic() - start
    log = (game / "console.log").read_text(encoding="latin1")
    if code or "Host_Error" in log or "Host_EndGame" in log:
        reports = sorted((game / "crashes").glob("crash_*.txt"))
        extra = f" Crash report {reports[-1]}" if reports else ""
        raise RuntimeError(f"Unexpected game exit {code & 0xffffffff:#x}. Inspect {game / 'console.log'}{extra}")
    if "Skipping extended draws" in log:
        raise RuntimeError("Extended shader constants unavailable. See console.log")
    if not mode.startswith("forward") and "Deferred lighting enabled" not in log:
        raise RuntimeError("Deferred renderer was not enabled")
    check_tour_commands(log, route)
    stats = parse_metrics(log, route)
    info = dict(map=name, mode=mode, width=opts.width, height=opts.height, fov_desired=opts.fov,
                elapsed=round(duration, 2), steps=stats, renderer_manifest="renderer.json")
    if opts.story:
        info["story_manifest"] = "story.json"
    sizes = re.findall(r"\[deferred\] screen RTs resized: back=(\d+)x(\d+) frame=(\d+)x(\d+)", log)
    if sizes and not mode.startswith("forward"):
        w, h, iw, ih = map(int, sizes[-1])
        info["backbuffer"] = [w, h]
        info["frame"] = [iw, ih]
        expected = opts.scale
        if expected is None and mode in ("960m", "native"):
            expected = 1.0 if mode == "native" else .75
        if (w, h) != (opts.width, opts.height):
            raise RuntimeError(f"Got {w}x{h} backbuffer instead of requested dimensions")
        if expected is not None and max(abs(iw - w*expected), abs(ih - h*expected)) > 4:
            raise RuntimeError(f"Unexpected render scale {iw}x{ih}")
    check_output_size(log, info)
    if paired:
        from meridian_taa_probe import assess_run
        info["taa_probe"] = assess_run(game, log, mode, rain=opts.probe_rain)
        del info["steps"]
    if opts.frames:
        csvs = sorted((game / "logs/meridian").glob("frames_*.csv"))
        if len(csvs) != 1:
            raise RuntimeError(f"Expected one frame trace, got {len(csvs)}")
        frames = read_capture(csvs[0])
        if len(frames) < sum(row["frames"] for row in stats):
            raise RuntimeError("Incomplete frame trace")
        info["trace_file"] = str(csvs[0].relative_to(root))
        info["trace"] = summarize(frames)
        if opts.profile_passes:
            info["profile_passes"] = collect_pass_peaks(log, frames)
            for kind, items in info["profile_passes"].items():
                if items:
                    top = items[0]
                    largest = sorted(top["passes"].items(), key=lambda pair: -pair[1])[:4]
                    print(f"{kind} peak on frame {top['frame']} at {top['seconds']:.2f}s "
                          f"{top['ms']:.2f} ms  " + "  ".join(f"{k} {v:.2f}" for k, v in largest))
        if opts.gpu_periods:
            gpu = info["trace"]["gpu"]
            if not gpu:
                raise RuntimeError(f"No resolved GPU periods. CPU trace preserved in {csvs[0]}")
            print(f"GPU end intervals {gpu['periods']} ({gpu['coverage_pct']:.2f}% of rows), "
                  f"{gpu['fps']:.2f} FPS, p95 {gpu['p95_ms']:.2f} ms, p99 {gpu['p99_ms']:.2f} ms")
        info["timeline"] = collect_timeline(log, frames, stats)
        print(f"Full trace {len(frames)} frames, {info['trace']['late_pct']:.2f}% beyond 16.67 ms")
    elif not opts.timing_only:
        captures = sorted((game / "screenshots").glob("*.jpg"), key=lambda p: p.stat().st_mtime_ns)
        if len(captures) != len(stats) or any(p.stat().st_size < 100 for p in captures):
            raise RuntimeError("Incomplete screenshots. See console.log")
        info["images"] = [str(p.relative_to(root)) for p in captures]
    if opts.bake:
        info["bake"] = check_fpgi(game / cache, bsp)
        print(f"Validated {info['bake']['valid']}/{info['bake']['total']} probes in {game / cache}")
    if opts.materials:
        catalog = game / "logs/meridian/materials.tsv"
        info["materials"] = read_materials(catalog, log)
        info["catalog"] = str(catalog.relative_to(root))
        print("Material inputs:", info["materials"])
        separate = catalog.with_name("separate.tsv")
        if separate.exists() or "[pbr] Wrote logs/meridian/separate.tsv" in log:
            info["separate"] = read_separate(separate)
            info["separate_catalog"] = str(separate.relative_to(root))
            print("Outside the opaque G-buffer:", info["separate"]["materials"])
    if opts.lightmaps:
        pages = info["lightmaps"] = read_lightmaps(game)
        print(f"Lightmaps: {pages['count']} pages, {pages['texels']:,} texels")
    (root / "summary.json").write_text(json.dumps(info, indent=2, ensure_ascii=False), encoding="utf-8")
    if paired:
        for slot, data in info["taa_probe"].items():
            print(f"{slot} exposed {data['exposed']['percent']}% incoming {data['incoming']['percent']}%")
        return root
    with (root / "timings.csv").open("w", encoding="utf-8", newline="") as f:
        writer = csv.DictWriter(f, fieldnames=["label"] + COLUMNS + ["over60_pct"])
        writer.writeheader()
        writer.writerows(stats)
    for r in stats:
        print(f"{r['label']:20} {r['fps']:6.2f} FPS   p95 {r['p95_ms']:5.2f} ms   "
              f"p99 {r['p99_ms']:5.2f} ms   >16.67 ms {r['over60_pct']:5.2f}%")

    return root


def arguments(argv=None):
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument("map", nargs="?", default="ep2_outland_06")
    ap.add_argument("--mod", type=Path, required=True, help="Installed hl2rpm directory")
    ap.add_argument("--sdk", type=Path, help="MP SDK directory, defaults to this Steam library")
    ap.add_argument("--stage", type=Path, help="Use DLLs, shaders and localization from a staged build")
    ap.add_argument("--story", type=Path,
                    help="Load NPC, dialogue, RPG and world tables and map sounds from a story export")
    ap.add_argument("--story-voices", action="store_true",
                    help="Include dialogue VCDs and matched voice takes for conversations in a --story tour")
    ap.add_argument("--renderer-manifest", type=Path,
                    help="Check renderer files against a previous renderer.json or package files.json")
    ap.add_argument("--bsp", type=Path, help="Run a private BSP. Supply matching --fpgi, --timed and "
                    "--story to include lighting caches or campaign scripts.")
    ap.add_argument("--mode", default="960m", choices=MODES)
    ap.add_argument("--hdr-level", type=int, choices=(0, 1, 2), help="Override mat_hdr_level before map load")
    ap.add_argument("--settings", type=Path, help="Trusted cfg to load before applying the selected preset")
    ap.add_argument("--probe-rain", action="store_true",
                    help="Repeat meridian_taa_probe.txt with live PCF rain and overcast HDR limits")
    ap.add_argument("--tour", type=Path, help="Trusted local devtour file, defaults to meridian_<map>.txt")
    ap.add_argument("--out", type=Path, default=Path.cwd() / "meridian_tests")
    ap.add_argument("--seconds", type=int, default=11, help="Dwell time per tour step (default 11 s)")
    ap.add_argument("--timeout", type=int, default=600)
    ap.add_argument("--fov", type=int, default=90, choices=range(75, 91), metavar="75..90",
                    help="Source base FOV, default 90 for the comparison tours")
    ap.add_argument("--width", type=int, default=1920)
    ap.add_argument("--height", type=int, default=1080)
    ap.add_argument("--frames", action="store_true",
                    help="Also save every frame, including camera cuts, without screenshots or GPU queries")
    profile_mode = ap.add_mutually_exclusive_group()
    profile_mode.add_argument("--profile-passes", action="store_true",
                              help="Capture a diagnostic frame trace with GPU pass and spike markers. "
                                   "This adds overhead. Use plain --frames for a benchmark.")
    profile_mode.add_argument("--gpu-periods", action="store_true",
                              help="Include asynchronous D3D9 GPU frame periods in --frames, without pass markers")
    ap.add_argument("--scale", type=float, help="Override the Deferred internal scale (0.5..1)")
    ap.add_argument("--lightmaps", action="store_true",
                    help="Dump BSP lightmap pages to RGB PFM on level exit and count their texels")
    ap.add_argument("--materials", action="store_true",
                    help="Export resident Deferred and separate-pass material catalogs after an image tour")
    ap.add_argument("--timed", type=Path, help="Per-map lighting build with verified fplus_tod data")
    ap.add_argument("--fpgi", type=Path, help="Load a checked GI cache for the chosen BSP")
    ap.add_argument("--bake", action="store_true", help="Generate a .fpgi in the isolated mod and validate it")
    ap.add_argument("--timing-only", action="store_true", help="Measure without writing screenshots")
    opts = ap.parse_args(argv)
    if opts.seconds < 4 or opts.timeout < 1 or opts.width < 640 or opts.height < 480:
        ap.error("Use at least 640x480, 4s steps and a positive timeout")
    return opts


def main():
    try:
        run(arguments())
    except (OSError, RuntimeError, ValueError, subprocess.SubprocessError) as exc:
        print(f"Meridian: {exc}", file=sys.stderr)
        return 1
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
