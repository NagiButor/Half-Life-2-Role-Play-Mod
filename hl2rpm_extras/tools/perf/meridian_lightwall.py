"""Measure the old colour contour on the illuminated plaster in d3_c17_12b.

Pass a capture from the 8-bit path first, then any number of candidates
made with meridian_lightwall.txt. Do not rediscover the edge on the candidate.
"""
import argparse
import json
from pathlib import Path

import numpy as np
from PIL import Image


def find_run(folder):
    if not (folder / "summary.json").is_file():
        (summary,) = folder.glob("*/summary.json")
        folder = summary.parent
    run = json.loads((folder / "summary.json").read_text(encoding="utf-8"))
    if (run.get("map") != "d3_c17_12b" or run.get("mode") != "960m" or
            run.get("fov_desired") != 90 or run.get("backbuffer") != [1920, 1080]):
        raise ValueError(f"Expected d3_c17_12b at 1920x1080 FOV 90 on 960m in {folder}")
    if len(run["steps"]) != len(run["images"]):
        raise ValueError("Missing captures")
    return {s["label"]: folder / p for s, p in zip(run["steps"], run["images"])}


def blue(path):
    with Image.open(path) as image:
        if image.size != (1920, 1080):
            raise ValueError(f"Unexpected image size for {path}")
        return np.asarray(image.convert("RGB").getchannel("B"), np.float32)


def trace(reference):
    # Only the old low-precision debug view has this abrupt 4:4 step.
    y = np.arange(512, 860)
    x = np.argmax(reference[y, 1270:1860] > 21, axis=1) + 1270
    keep = (x > 1300) & (x < 1810)
    x, y = x[keep], y[keep]
    if len(x) < 275 or np.ptp(x) < 150 or not 1350 <= np.min(x) <= 1400:
        raise ValueError("No original contour found. Use a reference from the 4:4 path.")
    return y[:, None], x[:, None] + np.arange(-12, 12)


def measure(channel, contour):
    a = channel[contour]
    step = a[:, 14:21].mean(axis=1) - a[:, 3:10].mean(axis=1)
    return round(float(np.median(np.abs(step))), 3)


KEYS = ("base", "surface8", "show", "aaoff", "fxaa", "smaa", "fine", "fixed",
        "detail", "moving", "night", "nightbare", "lit", "fog", "wet", "reset", "wall")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("reference", type=Path)
    parser.add_argument("candidate", type=Path, nargs="+")
    args = parser.parse_args()
    ref = find_run(args.reference)
    contour = trace(blue(ref["surface8"]))
    print("Rows on reference contour", len(contour[0]))
    for path in [args.reference, *args.candidate]:
        shots = find_run(path)
        missing = set(KEYS) - set(shots)
        if path != args.reference and missing:
            raise ValueError(f"Missing shots in {path}: {sorted(missing)}")
        result = {k: measure(blue(shots[k]), contour) for k in KEYS if k in shots}
        print(json.dumps({"run": str(path), "median_abs_blue_step": result}, indent=2))


if __name__ == "__main__":
    main()
