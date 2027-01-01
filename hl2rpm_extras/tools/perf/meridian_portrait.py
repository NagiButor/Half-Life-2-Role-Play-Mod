"""Check a paired Next of Kin portrait take, captured separately from timing.

Use unedited 1920 x 1080 Source startmovie TGA sequences and rpm_record_frames
CSVs from two real-time runs. See portrait.md. Provides measurements, not an
automatic verdict on image quality. No access to Steam or the running game.
"""
import argparse
import csv
import json
import math
from pathlib import Path

import numpy as np


def timing(filename, duration):
    if not math.isfinite(duration) or duration <= 0:
        raise ValueError("Duration must be positive")
    with filename.open(encoding="utf-8-sig", newline="") as src:
        rows = list(csv.DictReader(src))
    cols = ("frame", "seconds", "frame_ms", "x", "y", "z", "pitch", "yaw")
    a = np.array([[float(r[col]) for col in cols] for r in rows])
    if len(a) < 2 or not np.isfinite(a).all() or a[-1, 1] < duration:
        raise ValueError(f"Missing or short recording {filename}")
    if a[0, 1] > .10 or np.any(np.diff(a[:, 0]) != 1) or np.any(np.diff(a[:, 1]) <= 0):
        raise ValueError("Expected a single continuous trace starting at the first frame")
    sample = a[a[:, 1] < duration]
    if len(sample) < 2 or np.any(sample[:, 2] <= 0):
        raise ValueError("No usable frametimes")
    if max(np.ptp(sample[:, 3:6], axis=0)) > 1 or max(np.ptp(sample[:, 6:], axis=0)) > .75:
        raise ValueError("The camera moved during the steady take")
    ms = sample[:, 2]
    if abs(ms.sum() * .001 - sample[-1, 1]) > .05:
        raise ValueError("Frame and trace durations disagree")
    return dict(frames=len(ms), mean_fps=1000 / ms.mean(),
                p50_ms=np.median(ms), p95_ms=np.percentile(ms, 95),
                p99_ms=np.percentile(ms, 99), worst_ms=ms.max(),
                over60=int((ms > 1000 / 60).sum()), late_pct=100 * (ms > 1000 / 60).mean(),
                pose=np.median(sample[:, 3:], axis=0).tolist())


def pair(before, after, duration=9.5):
    a, b = timing(before, duration), timing(after, duration)
    if not np.allclose(a["pose"], b["pose"], rtol=0, atol=(1, 1, 1, .75, .75)):
        raise ValueError("Viewpoints differ")
    return dict(duration=duration, before=a, after=b)


def images(directory):
    # The roof and windows remain still while the passenger turns and speaks.
    # Keep the HUD and the animated head out of the static-window measurement.
    from PIL import Image
    previous = None
    samples = []
    for i in range(60, 240, 3):
        with Image.open(directory / f"portrait{i:04d}.tga") as image:
            if image.size != (1920, 1080):
                raise ValueError("Clip must be raw 1080p")
            patch = np.asarray(image.crop((696, 100, 1126, 332)).convert("L"), dtype=float)
        if patch.std() < 12.0:
            raise ValueError(f"Window crop lost contrast at frame {i}")
        # Mean absolute second difference across and down. This also responds
        # to edges. Inspect the paired film to distinguish noise from texture.
        detail = (abs(np.diff(patch, n=2, axis=0)).mean() +
                  abs(np.diff(patch, n=2, axis=1)).mean()) / 2
        if previous is not None:
            samples.append((patch.mean(), patch.std(), detail, abs(patch-previous).mean()))
        previous = patch
    return dict(zip(("mean", "contrast", "second_difference", "change_50ms"),
                    np.mean(samples, axis=0).tolist()))


def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument("before_csv", type=Path)
    p.add_argument("after_csv", type=Path)
    p.add_argument("--seconds", type=float, default=9.5)
    p.add_argument("--movies", type=Path, nargs=2, metavar=("BEFORE", "AFTER"))
    args = p.parse_args()
    result = pair(args.before_csv, args.after_csv, args.seconds)
    if args.movies:
        for key, path in zip(("before", "after"), args.movies):
            result[key]["window"] = images(path)
    print(json.dumps(result, indent=2, allow_nan=False))


if __name__ == "__main__":
    main()
