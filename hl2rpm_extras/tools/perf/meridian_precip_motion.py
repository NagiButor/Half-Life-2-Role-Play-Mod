"""Temporal contrast in fixed views from meridian_precip_motion.txt.

A screen-space measurement, not a count of live particles. Vehicle,
lightning and camera motion contaminate it. Inspect the videos as well.
"""
import argparse
from collections import deque
from pathlib import Path
import json

import numpy as np
from PIL import Image


def score(window):
    """Short positive and negative changes relative to both adjacent views."""
    a, sample, b = window
    left = sample.astype(np.int16) - a
    right = sample.astype(np.int16) - b
    # Remove common exposure changes, including the dark adaptation outside.
    for values in (left, right):
        values -= int(np.median(values[::4, ::4]))
    peak = np.minimum(left, right)
    dip = np.maximum(left, right)
    return [float(np.mean(peak >= 6) * 100), float(np.mean(peak >= 15) * 100),
            float(np.mean(dip <= -6) * 100)]


def read(run, name, lag):
    src = run / "hl2rpm"
    buf = deque(maxlen=2 * lag + 1)
    rows = []
    for i in range(9, 145, 2):
        with Image.open(src / f"mdn_{name}{i:04}.tga") as im:
            if im.size not in ((1920, 1080), (1280, 720)):
                raise ValueError("Expected a 720p or 1080p capture")
            w, h = im.size
            # The near half of the street, avoiding the bright sky. The ash
            # shot uses a different wall, the interior shot an enclosed hall.
            crop = (w//30, h//5, w*7//15, h*4//5)
            if name in ("quiet", "ash"):
                crop = (w//5, h//6, w*3//4, h*4//5)
            buf.append(np.asarray(im.crop(crop).convert("L")))
        if len(buf) == buf.maxlen:
            rows.append(score((buf[0], buf[lag], buf[-1])))
    med = np.median(rows, axis=0)
    return dict(frames=len(rows), spacing=lag * 2, bright_pct=round(float(med[0]), 4),
                highlight_pct=round(float(med[1]), 4), dark_pct=round(float(med[2]), 4))


def measure(run, clips):
    if not (run / "summary.json").is_file():
        (summary,) = run.glob("*/summary.json")
        run = summary.parent
    meta = json.loads((run / "summary.json").read_text(encoding="utf-8"))
    if meta.get("map") != "d1_trainstation_02" or meta.get("fov_desired") != 90:
        raise ValueError("Use the station tour at FOV 90")
    names = {s["label"] for s in meta["steps"]}
    if set(clips) - names:
        raise ValueError(f"Missing shots in {run}")
    return {name: read(run, name, 3 if name in ("ash", "ice") else 1) for name in clips}


if __name__ == "__main__":
    cli = argparse.ArgumentParser(description=__doc__)
    cli.add_argument("run", type=Path, nargs="+")
    for path in cli.parse_args().run:
        print(path)
        print(json.dumps(measure(path, ("fine", "rain", "black", "ice", "ash", "quiet")), indent=2))
