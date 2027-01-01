"""Measure the excess reflection below West Station's two glazed roof slopes.

Run meridian_clerestory.txt in an empty screenshots folder on c27_station.
Use 1920x1080, FOV 90, the 960M profile, regular exposure and JPEG 98.
Only compare like-for-like maps, camera and light settings. This checks
large screen-space defects. Inspect all eight frames for geometry, wet
reflections, faces and fine detail, separately from GPU timing.
"""
import argparse
import json
from pathlib import Path
import re

import numpy as np
from PIL import Image


def load(path):
    with Image.open(path) as source:
        if source.size != (1920, 1080):
            raise ValueError(f"Wrong resolution for {path}")
        # Display-referred luma in JPEG levels, not scene radiance or nits.
        return np.asarray(source.convert("RGB"), dtype=np.float32) @ np.array(
            (.2126, .7152, .0722), dtype=np.float32)


def floor(image):
    # Same row on either side of the guard rail and directly under the ridge.
    row = image[717:767]
    bands = [float(row[:, left:right].mean())
             for left, right in ((180, 505), (865, 1037), (1396, 1652))]
    left, centre, right = bands
    return dict(bands=[round(b, 2) for b in bands],
                excess=round(max(left, right) - centre, 2))


def audit(files):
    if len(files) != 8:
        raise ValueError("Expected eight captures from meridian_clerestory.txt")
    frames = [load(f) for f in files]
    result = {key: floor(frames[i]) for key, i in (("dry", 0), ("rain", 4), ("night", 6))}
    # The adjacent staircase is lit. Catch broad changes in exposure,
    # disabling specular or losing all the sunlit tread detail.
    treads = frames[1][498:830, 620:1140]
    result["stair_p05_p50_p95"] = np.percentile(treads, (5, 50, 95)).round(2).tolist()
    problems = []
    for mode in ("dry", "rain"):
        if result[mode]["excess"] > 32:
            problems.append(f"{mode} floor has a broad highlight at the side of the roof")
    if not 50 <= result["dry"]["bands"][1] <= 165:
        problems.append("Check exposure, camera and the light under the ridge")
    if np.mean(result["night"]["bands"]) >= np.mean(result["dry"]["bands"]) - 10:
        problems.append("Check day/night response on the platform")
    low, mid, high = result["stair_p05_p50_p95"]
    if not 55 < mid < 180 or high - low < 48:
        problems.append("Stair lighting or local contrast lost")
    if any(frame.std() < 5 for frame in frames):
        problems.append("Blank capture")
    result["issues"] = problems
    return result


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("screenshots", type=Path)
    args = parser.parse_args()
    paths = sorted(p for p in args.screenshots.iterdir() if p.is_file()
                   and re.fullmatch(r"c27_station\d{4}\.jpg", p.name, re.I))
    report = audit(paths)
    print(json.dumps(report, indent=2))
    return int(bool(report["issues"]))


if __name__ == "__main__":
    raise SystemExit(main())
