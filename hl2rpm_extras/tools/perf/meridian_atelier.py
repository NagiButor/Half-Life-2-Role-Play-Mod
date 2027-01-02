"""Check Meridian's reflection paths on the north light above Terez.

Use meridian_atelier.txt on c27_square at 1920x1080 and FOV 90.
The log proves both paths were taken. The controls catch an inactive
switch or a broken glass mask even when both renders are equally dark.
"""
from __future__ import annotations

import argparse
import json
from pathlib import Path
import re

import numpy as np
from PIL import Image


# Left, middle and right panes. The rail and sky measure exposure drift.
SAMPLES = ((790, 426, 840, 469), (903, 427, 982, 495), (1083, 426, 1140, 486),
           (941, 328, 1002, 351), (946, 243, 1055, 269))
LABELS = "warm combined separate plain restore blend projected mirror late rain dusk night".split()


def trace(log):
    if not re.search(r"(?mi)^\[pbr\] models/city27/west_north_light .*DEFERRED_MODEL .*glass=5\b", log):
        raise ValueError("Missing uniform model glass in the material report")
    path = {}
    current = label = cube = None
    for line in log.splitlines():
        mark = re.match(r"\[probe-view\] f\d+ combined=([01]) first=(\S+)", line)
        if mark:
            current, cube = int(mark[1]), mark[2]
        tag = re.fullmatch(r"BENCH_(\w+)", line.strip())
        if tag:
            label = tag[1]
        if label and line.startswith("[tour] step "):
            if label in path:
                raise ValueError(f"Repeated shot {label}")
            if label in ("projected", "mirror") and (not cube or not cube.startswith("maps/c27_square/")):
                raise ValueError("No local square probe on the window")
            if label in ("combined", "separate", "plain", "restore") and cube != "-":
                raise ValueError("Local probe still active during the sky control")
            path[label] = current
            label = None
    if list(path) != LABELS:
        raise ValueError("Missing or reordered atelier shots")
    # Four-way time-of-day blends can legitimately fall back to a
    # separate pass. Isolate the two paths with local cubes disabled.
    for label, mode in (("combined", 1), ("separate", 0), ("plain", 1),
                        ("restore", 1), ("mirror", 0)):
        if path[label] != mode:
            raise ValueError(f"Wrong reflection path for {label}")
    return path


def patches(path):
    with Image.open(path) as frame:
        if frame.size != (1920, 1080):
            raise ValueError("Expected 1920x1080")
        frame = frame.convert("L")
        return tuple(np.asarray(frame.crop(r), dtype=np.float32) for r in SAMPLES)


def measure(views):
    def avg(row):
        return np.array([float(np.mean(a)) for a in row])

    def error(a, b):
        # Compare pixel by pixel. A swapped highlight can leave the
        # average unchanged. Tolerate TAA's residual subpixel jitter.
        return max(float(np.percentile(np.abs(x-y), 90)) for x, y in
                   zip(views[a][:3], views[b][:3]))

    levels = {k: avg(v) for k, v in views.items()}
    day = levels["combined"]
    if day[4] < 115 or day[4] <= max(day[:3]) + 35:
        raise ValueError("Check the camera, sky and time of day")
    delta = day - levels["plain"]
    if min(delta[:3]) < 5 or abs(delta[3]) > 3 or abs(delta[4]) > 3:
        raise ValueError("Window mask missing or spilling onto masonry or sky")
    if any(levels["night"][:3] > day[:3] * .60):
        raise ValueError("Daylight retained at night")
    comparisons = {}
    for a, b in (("combined", "separate"), ("combined", "restore"), ("projected", "mirror")):
        err = error(a, b)
        comparisons[a + "_" + b] = round(err, 2)
        if err > 4:
            raise ValueError(f"{a} / {b} diverged by {err:.1f} at the 90th percentile")
    return dict(p90_abs_error=comparisons, luma={k: v.round(2).tolist() for k, v in levels.items()})


def inspect(root):
    game = root / "hl2rpm"
    log = (game / "console.log").read_text(encoding="latin1")
    route = trace(log)
    images = sorted((game / "screenshots").glob("c27_square*.jpg"))
    if len(images) != len(route):
        raise ValueError("Unexpected number of screenshots")
    return dict(paths=route, **measure({k: patches(p) for k, p in zip(route, images)}))


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("run", type=Path)
    print(json.dumps(inspect(parser.parse_args().run), indent=2))
