#!/usr/bin/env python3
"""Check first-person exclusions and third-person vectors in the two body tours.

Pass the staged hl2rpm directories for meridian_body_station.txt and
meridian_body_square.txt in that order. Run both in the 960m preset,
16:9, FOV 90, with campaign scripts. Requires NumPy and Pillow.
"""
import argparse
import json
from pathlib import Path
import re

import numpy as np
from PIL import Image


def samples(game, level, routes):
    log = (game / "console.log").read_text(encoding="latin1")
    tags = re.findall(r'\[tour\] step \d+ "echo MOTION_(\w+);', log)
    want = [f"{name}_{mode}" for name in routes for mode in (3, 4, 2, 0)]
    if tags != want or "setpos into world" in log:
        raise ValueError(f"Incomplete or misplaced camera on {level}: {tags}")
    for name, mode in (("r_deferred_aa", 4), ("r_deferred_taau", 1)):
        if f'"{name}" = "{mode}"' not in log:
            raise ValueError(f"{level} requires {name} {mode}")
    if level == "square" and re.findall(r'"cl_rpm_tp" = "(\d+)"', log) != ["0", "1", "0"]:
        raise ValueError("The game did not switch out of and back to first person")
    images = sorted((game / "screenshots").glob(f"c27_{level}*.jpg"))
    if len(images) != len(tags):
        raise ValueError(f"Expected {len(tags)} captures on {level}, found {len(images)}")
    return dict(zip(tags, images))


def pixels(path):
    with Image.open(path) as f:
        w, h = f.size
        if 9 * w != 16 * h:
            raise ValueError(f"Expected a 16:9 capture, got {f.size}")
        return np.asarray(f.convert("RGB")).transpose(2, 0, 1)


def measure(images, route):
    r, g, b = pixels(images[route + "_4"])
    # Exposure and JPEG can shift the green field below 165 on the
    # walk towards daylight. Test a dominant green channel with margin.
    green = (r < 60) & (g > 110) & (b < 66)
    yellow = (r > 172) & (g > 145) & (b < 125)
    blue = (b > 134) & (g < 62) & (r < 65)
    # Wind in the distant trees also writes vectors. Restrict the
    # character check to the foreground, not the sky or the crown.
    h, w = r.shape
    body = np.s_[int(h * .55):, int(w * .31):int(w * .69)]
    r, g, b = pixels(images[route + "_3"])
    obj = (r > 184) & (g < 55) & (b < 55)
    r, g, b = pixels(images[route + "_2"])
    reject = (r > 184) & (g < 55) & (b < 55)
    return dict(area=float((green | yellow).mean()), vectors=float(obj[body].mean()),
                inside=float(yellow[body].mean()), outside=float(blue[body].mean()),
                rejected=float(reject[body].mean()))


def check(station, square):
    shots = samples(station, "station", ("Aisle", "Boots"))
    shots.update(samples(square, "square", ("Shoulder", "Clear")))
    values = {key: measure(shots, key) for key in ("Aisle", "Boots", "Shoulder", "Clear")}
    failures = []
    for name, m in values.items():
        # Screen coverage, not a fixed pixel count. The square can
        # contain other people and the carriage can have a passenger.
        if name != "Shoulder" and m["area"] > .9:
            failures.append(f"{name} includes the eye in the depth region")
        if name == "Shoulder":
            if min(m["vectors"], m["inside"]) < .04 or m["outside"] > .002:
                failures.append("Shoulder lost body motion or clipped the local model")
        if name == "Boots" and (m["vectors"] > .01 or m["rejected"] < .02):
            failures.append("First-person body should invalidate history without rigid vectors")
    return values, failures


def main():
    args = argparse.ArgumentParser(description=__doc__)
    args.add_argument("station", type=Path)
    args.add_argument("square", type=Path)
    opts = args.parse_args()
    measurements, failures = check(opts.station, opts.square)
    print(json.dumps(dict(samples=measurements, errors=failures), indent=2))
    return int(bool(failures))


if __name__ == "__main__":
    raise SystemExit(main())
