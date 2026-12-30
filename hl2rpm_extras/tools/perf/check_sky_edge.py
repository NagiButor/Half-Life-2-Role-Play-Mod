"""Catch rejected HDR history on a wire against a distant 3D sky.

Use meridian_sky_edge.txt and the isolated QA client. Capture times
include GPU readback and must never be used for performance claims.
"""
import argparse
import json
from pathlib import Path
import re

import numpy as np

from meridian_taa_probe import read_pair

DISPLAY = (1920, 1080)
CROP = (748, 32, 400, 152)


def wire(values, lo, hi):
    # The line sags. Measure around its nominal direction, not on a single pixel.
    x = np.arange(lo, hi)
    y = np.rint(86 + .294 * (x-890)).astype(int)
    dy = np.arange(-14, 15)
    patch = values[:, y + dy[:, None] - 32, x-748]
    bg = np.median(patch, axis=1, keepdims=True)
    contrast = np.maximum(bg-patch-.012, 0)
    centroid = (contrast * dy[None,:,None]).sum(axis=1) / np.maximum(contrast.sum(axis=1), .001)
    return centroid, contrast.max(axis=1), contrast.sum(axis=1)


def measure(layers):
    raw, resolved, depth = layers[:, -24:]
    output = {}
    for key, values in (("raw", raw), ("taa", resolved)):
        left, right = [wire(values, lo, lo+44)[0] for lo in (825, 970)]
        pos, peak, area = wire(values, 902, 946)
        # Subtract the sway shared by the line on either side of the
        # skyline. Use the same input frames to check visible contrast.
        outer = np.hstack([left, right])
        sway = np.median(outer-outer.mean(axis=0), axis=1, keepdims=True)
        residual = pos-sway
        output[key] = dict(shift=float(pos.std(axis=0).mean()),
                           jitter=float(residual.std(axis=0).mean()),
                           sway=float(sway.std()), strength=float(peak.mean()),
                           floor=float(np.percentile(peak, 5)), area=float(area.mean()))
    output["overflow"] = float((np.abs(depth[:, 32:96, 154:198]) >= 65504).mean())
    return output


def check(stats, native=False, wind=False):
    raw, taa = stats["raw"], stats["taa"]
    failures = []
    if stats["overflow"]:
        failures.append("FP16 depth is saturated against the 3D sky")
    # At native resolution the jitter displaces both neighbouring
    # sections together, so the uncorrected position must vary.
    source = raw["shift"] if native else raw["jitter"]
    if raw["floor"] < .08 or (not wind and source < .06):
        failures.append("Missing wire or no subpixel coverage change in the source")
    if not (.68 * raw["area"] < taa["area"] < 1.35 * raw["area"]
            and taa["floor"] > .43 * raw["strength"]):
        failures.append("Wire contrast or coverage lost")
    if not wind and taa["jitter"] > min(.115, source * .55):
        failures.append("Unstable coverage at the sky boundary")
    return failures


def inspect(root):
    if not (root / "summary.json").is_file():
        reports = list(root.glob("*/summary.json"))
        if len(reports) != 1:
            raise ValueError("Select one sky edge run")
        root = reports[0].parent
    report = json.loads((root / "summary.json").read_text(encoding="utf-8"))
    cfg = Path(__file__).with_name("meridian_sky_edge.txt")
    labels = re.findall(r"\becho BENCH_(\w+)", cfg.read_text(encoding="utf-8"))
    if (report.get("map") != "d1_trainstation_02" or report.get("mode") != "960m"
            or report.get("fov_desired") != 76 or report.get("backbuffer") != list(DISPLAY)
            or [s["label"] for s in report["steps"]] != labels):
        raise ValueError("Expected the 1080p 960m sky edge tour with FOV 76")

    log = (root / "hl2rpm/console.log").read_text(encoding="utf-8", errors="replace")
    for key, slot in (("line", 4), ("flat", 5), ("nativeout", 6), ("gust", 1)):
        # Hardware readbacks can outlast a wall-clock stop. A take ends
        # before the next camera is armed, including on rotating disks.
        start = log.find("BENCH_" + key + " ")
        step = labels.index(key) + 1
        end = log.find(f"[tour-aa] step={step} ", start)
        if (start < 0 or end < 0 or f"submitted 48 frames for slot {slot}" not in log[start:end]
                or f"[tour-spin] step={step} sample=0 fps=60" not in log[start:end]):
            raise ValueError(f"Camera or render settings changed before {key} completed")

    folder = root / "hl2rpm/logs/meridian"
    runs = {}
    for name, slot in (("sky", 4), ("flat", 5), ("native", 6), ("wind", 1)):
        resolution, values = read_pair(folder, slot, check_phase=True, display=DISPLAY,
                                       window=CROP, count=48)
        if resolution != (DISPLAY if slot == 6 else (1440, 810)):
            raise ValueError(f"Unexpected internal resolution in {name}")
        runs[name] = measure(values)
    return runs


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("root", type=Path)
    result = inspect(parser.parse_args().root)
    print(json.dumps(result, indent=2))
    errors = [f"{key}: {err}" for key, stats in result.items()
              for err in check(stats, native=key == "native", wind=key == "wind")]
    if errors:
        raise SystemExit("\n".join(errors))
