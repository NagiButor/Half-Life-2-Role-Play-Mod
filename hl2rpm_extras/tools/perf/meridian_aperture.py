"""Measure the shaft pass on the square and in the EP2 barn.

Run meridian.py once per map and build using meridian_viaduct.txt and
meridian_hayloft.txt. Requires numpy and opencv-python-headless. See shafts.md.
"""
import argparse
import hashlib
import json
from pathlib import Path

VIEWS = {"viaduct": ("c27_square", 3), "hayloft": ("ep2_outland_07", 2)}
SIZE = (1920, 1080)


def read_run(directory, name):
    meta = json.loads((directory / "summary.json").read_bytes())
    level, count = VIEWS[name]
    expected = [f"{name}{i}_{state}" for i in range(count) for state in ("on", "off")]
    if (meta["map"], meta["mode"], meta["width"], meta["height"], meta["fov_desired"]) != (
            level, "960m", *SIZE, 90):
        raise ValueError(f"Expected {level}, 960m, 1920x1080, FOV 90")
    if [step["label"] for step in meta["steps"]] != expected:
        raise ValueError(f"Expected the shot sequence in meridian_{name}.txt")
    folder = (directory / "hl2rpm/screenshots").resolve()
    paths = [(directory / file).resolve() for file in meta["images"]]
    if any(p.parent != folder or p.suffix.lower() != ".jpg" for p in paths):
        raise ValueError("Expected local meridian.py screenshots")
    if len(set(paths)) != len(expected) or len(paths) != len(expected):
        raise ValueError("Expected a separate on/off capture for each view")
    return paths


def luma(path):
    import cv2
    import numpy as np

    frame = cv2.imdecode(np.fromfile(path, np.uint8), cv2.IMREAD_COLOR)
    if frame is None or frame.shape != (SIZE[1], SIZE[0], 3):
        raise ValueError(f"Wrong capture size or format at {path}")
    # Skip diagnostics and corner overlays. Report display luma, not radiance.
    return frame[132:1032] @ np.array([.0722, .7152, .2126], dtype=np.float32)


def compare(before, after):
    import numpy as np

    on, off, new_on, new_off = map(luma, [*before, *after])
    stable = np.abs(off - new_off) < 4
    if stable.mean() < .75:
        raise ValueError("Unmatched controls. Check the camera, weather, exposure and moving props.")

    def meter(delta):
        return {key: round(float(x), 2) for key, x in
                zip(("mean", "p97"), (delta.mean(), np.percentile(delta, 97)))}

    return dict(coverage=round(float(stable.mean()), 3),
                before=meter((on - off)[stable]), after=meter((new_on - new_off)[stable]))


def analyse(name, before, after):
    if name == "viaduct":
        digest = [hashlib.sha256((run / "hl2rpm/maps/c27_square.bsp").read_bytes()).digest()
                  for run in (before, after)]
        if digest[0] != digest[1]:
            raise ValueError("Use --bsp with the same West Square on both builds")
    runs = [read_run(folder, name) for folder in (before, after)]
    return [compare(*(paths[i:i + 2] for paths in runs)) for i in range(0, len(runs[0]), 2)]


def check(name, stats):
    for i, row in enumerate(stats):
        old, new = row["before"]["p97"], row["after"]["p97"]
        if old < 15:
            raise ValueError(f"{name}{i} has no bright reference. Use the original shader as baseline.")
        if name == "viaduct" and not 2 <= new <= .6 * old:
            raise ValueError(f"Check missing shafts or a daylight veil under the bridge at view {i}")
        if name == "hayloft" and not .75 * old <= new <= 1.2 * old:
            raise ValueError(f"Check sun shafts under the slatted roof at view {i}")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("tour", choices=VIEWS)
    parser.add_argument("before", type=Path)
    parser.add_argument("after", type=Path)
    args = parser.parse_args()
    result = analyse(args.tour, args.before, args.after)
    print(json.dumps(result, indent=2))
    check(args.tour, result)
