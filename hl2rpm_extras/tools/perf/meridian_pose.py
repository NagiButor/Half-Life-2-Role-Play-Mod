#!/usr/bin/env python3
"""Compare the silhouette of a waving citizen with a fresh native render.

Use the hl2rpm folders produced by meridian_pose_reference.txt (native)
and meridian_temporal_pose.txt (960m or native). Requires Pillow and NumPy.
"""
import argparse
import json
from pathlib import Path

import numpy as np
from PIL import Image


def read_frames(run: Path, sequence: str, count: int) -> np.ndarray:
    frames = []
    for i in range(count):
        path = run / f"mdn_{sequence}{i:04d}.tga"
        with Image.open(path) as image:
            if image.size != (1280, 720):
                raise ValueError(f"Unexpected resolution in {path}")
            frames.append(np.array(image.crop((494, 164, 784, 432)).convert("L")))
    return np.stack(frames)


def expand(mask: np.ndarray, radius: int = 2) -> np.ndarray:
    """Binary dilation in XY only. Do not wrap across image borders."""
    result = mask.copy()
    for axis in (1, 2):
        src = np.swapaxes(result, axis, 2)
        dest = src.copy()
        for k in range(1, radius + 1):
            dest[:, :, k:] |= src[:, :, :-k]
            dest[:, :, :-k] |= src[:, :, k:]
        result = np.swapaxes(dest, axis, 2)
    return result


def measure(ref: np.ndarray, empty: np.ndarray, trial: np.ndarray) -> dict:
    """Ignore the moving tree, soft silhouette edges and uncertain midtones."""
    if ref.shape != trial.shape or len(ref) < 108 or ref.shape[1:] != empty.shape[1:]:
        raise ValueError("Incomplete or incompatible captures")
    sky = ~expand((empty.min(axis=0) < 115)[None], 3)[0]
    body = (ref < 76) & sky
    seen = (trial < 76) & sky
    covered = expand(body)
    interior = ~expand(~body)
    visible = expand(seen)
    # Never consult padding or a wrapped frame at either end of the movie.
    recent = np.zeros_like(body)
    for age in range(1, 5):
        recent[age:] |= body[:-age]
    exposed = recent & ~covered & (ref > 115)
    if min(exposed.sum(), interior.sum()) < 10000:
        raise ValueError("Reference needs the full wave against unobstructed sky")
    for mask in (body, seen):
        area = mask[15:100].sum(axis=(1, 2))
        if np.ptp(area) < 500 or np.median(area) < 400:
            raise ValueError("Missing or stationary actor")

    # A server animation and the Source movie command can start a few
    # ticks apart. Match the visible pose locally before measuring it.
    # A missing limb carries twice the penalty of a remnant behind it.
    offsets = []
    errors = dict(background=[0, 0, 0], interior=[0, 0, 0])
    for i in range(15, 100):
        def cost(j):
            missing = np.count_nonzero(body[j] & ~visible[i])
            extra = np.count_nonzero(seen[i] & ~covered[j])
            return 2 * missing + extra + abs(j - i) * 0.2

        j = min(range(i - 8, i + 9), key=cost)
        offsets.append(j - i)
        diff = np.abs(trial[i].astype(np.int16) - ref[j])
        for key, band in (("background", exposed[j]), ("interior", interior[j])):
            d = diff[band]
            errors[key][0] += d.size
            errors[key][1] += int(np.count_nonzero(d > 80))
            errors[key][2] += int(d.sum())

    report = dict(frames=len(offsets), median_offset=float(np.median(offsets)))
    for key, (count, high, total) in errors.items():
        if count < 10000:
            raise ValueError("Not enough matched samples")
        report[key] = dict(samples=count, errors_over_80=high,
                           percent=round(high * 100 / count, 3), mae=round(total / count, 3))
    return report


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("reference", type=Path)
    parser.add_argument("trial", type=Path, nargs="+")
    args = parser.parse_args()
    ref = read_frames(args.reference, "arms", 109)
    empty = read_frames(args.reference, "armsky", 12)
    for run in args.trial:
        result = measure(ref, empty, read_frames(run, "arms", 109))
        print(json.dumps(dict(path=str(run), **result), indent=2))


if __name__ == "__main__":
    main()
