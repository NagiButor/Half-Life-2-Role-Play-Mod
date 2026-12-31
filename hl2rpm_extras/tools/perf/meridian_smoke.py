"""Track the thin persistent rim left by TAA over flowing smoke in d3_c17_06a.

Use meridian_smoke.txt, FOV 90. Measured in final LDR code values.
The sampled arc is fixed to the static camera in the three locked shots.
The moving-camera segment is for visual inspection only.
"""
import argparse
import json
from pathlib import Path

import numpy as np
from PIL import Image


def ring(size):
    w, h = size
    if size not in ((1280, 720), (1920, 1080)):
        raise ValueError(f"Unexpected capture size {size}")
    # 2-pixel second difference on radial lines, avoiding the step below the axle.
    t = np.linspace(-1.37, 1.37, 221)
    r = np.arange(75, 90)[:, None]
    x = np.floor((803.5 + r * np.sin(t)) * w / 1920).astype(int)
    y = np.floor((634.5 - r * np.cos(t)) * h / 1080).astype(int)
    return y, x


def radial(view, arc):
    values = view[arc].astype(np.float32)
    relief = np.abs(values[4:] + values[:-4] - 2 * values[2:-2]) * 0.5
    peak = np.max(relief, axis=0)
    return np.array((values.mean(axis=0), peak))


def strength(samples):
    values, peak = samples
    return (float(values.mean()), float(np.percentile(peak, 90)),
            float(np.mean(peak > 5)))


def luma_bins(samples):
    # Compare two different phases of the plume at matching local brightness.
    luminance, peak = np.concatenate(samples, axis=1)
    slot = np.clip(luminance.astype(int) // 4, 0, 63)
    return np.bincount(slot, minlength=64), np.bincount(slot[peak > 5], minlength=64)


def matched(a, b):
    count = np.minimum(a[0], b[0])
    valid = count >= 36
    weight = count[valid]
    if not len(weight):
        raise ValueError("No overlap in the plume luma distributions")

    def score(h):
        return round(float(np.average(h[1][valid] / h[0][valid], weights=weight)), 4)
    return {"shared": int(weight.sum()), "before": score(a), "after": score(b)}


def measure(folder, group, size, bins):
    seq = sorted(folder.glob(f"mdn_{group}[0-9][0-9][0-9][0-9].tga"))
    if len(seq) < 98 or any(p.name != f"mdn_{group}{i:04d}.tga"
                           for i, p in enumerate(seq[:98])):
        raise ValueError(f"Incomplete {group} recording in {folder}")
    samples = []
    for frame in seq[12:98:2]:
        with Image.open(frame) as img:
            if img.size != size:
                raise ValueError(f"Frame dimensions changed in {frame}")
            samples.append(radial(np.asarray(img.convert("L")), ring(img.size)))
    bins[group] = luma_bins(samples)
    a = np.asarray([strength(s) for s in samples])
    return {k: round(float(v), 3) for k, v in (
        ("mean_luma", np.mean(a[:, 0])),
        ("variation", np.std(a[:, 0])),
        ("median_rim", np.median(a[:, 1])),
        ("p90_rim", np.percentile(a[:, 1], 90)),
        ("strong_fraction", np.mean(a[:, 2])))}


def ramp_samples(arr):
    # The dry wheel should have contrast. Restrict this metric to
    # rays already filled by smoke, including the dim last billows.
    mask = (arr[:, 0] >= 8) & (arr[:, 0] <= 56)
    if mask.sum() < 256:
        raise ValueError("Not enough smoke across the sampled arc")
    return np.stack((arr[:, 0][mask], arr[:, 1][mask]))


def measure_ramp(folder, group, size, bins):
    frames = sorted(folder.glob(f"mdn_{group}[0-9][0-9][0-9][0-9].tga"))
    if len(frames) < 300 or any(p.name != f"mdn_{group}{i:04d}.tga"
                                for i, p in enumerate(frames[:315])):
        raise ValueError(f"Incomplete {group} recording in {folder}")
    samples = []
    for path in frames[6:315:3]:
        with Image.open(path) as img:
            if img.size != size:
                raise ValueError(f"Frame dimensions changed in {path}")
            samples.append(radial(np.asarray(img.convert("L")), ring(img.size)))
    a = np.stack(samples)
    first = float(a[:10, 0].mean())
    last = float(a[-10:, 0].mean())
    if (last - first) * (1 if group == "rise" else -1) < 12:
        raise ValueError(f"Missing smoke transition in {group}")
    accepted = ramp_samples(a)
    bins[group] = luma_bins([accepted])
    return {"start_luma": round(first, 2), "end_luma": round(last, 2),
            "rays": int(accepted.shape[1]),
            "strong_fraction": round(float((accepted[1] > 5).mean()), 5)}


def report(folder, bins, ramp=False):
    if folder.name != "hl2rpm":
        if (folder / "summary.json").is_file():
            folder = folder / "hl2rpm"
        else:
            (folder,) = folder.glob("*/hl2rpm")
    meta = json.loads((folder.parent / "summary.json").read_text(encoding="utf-8"))
    if (meta.get("map") != "d3_c17_06a" or meta.get("mode") != "960m"
            or meta.get("fov_desired") != 90 or meta.get("backbuffer") not in
            ([1280, 720], [1920, 1080])):
        raise ValueError("Expected meridian_smoke.txt, FOV 90 and 960m")
    size = tuple(meta["backbuffer"])
    if bins and bins["size"] != size:
        raise ValueError("Reference and candidate must have the same resolution")
    bins["size"] = size
    if ramp:
        return {k: measure_ramp(folder, k, size, bins) for k in ("rise", "fall")}
    return {k: measure(folder, k, size, bins) for k in ("smoke", "fine", "zero")}


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("run", type=Path, nargs="+")
    parser.add_argument("--ramp", action="store_true", help="Read meridian_smoke_ramp.txt recordings")
    args = parser.parse_args()
    ref = {}
    for arg in args.run:
        bins = {"size": ref["size"]} if ref else {}
        scores = {"path": str(arg), **report(arg, bins, args.ramp)}
        if ref:
            scores["matched_strong_fraction"] = {
                k: matched(ref[k], bins[k]) for k in scores if k != "path"
            }
        else:
            ref = bins
        print(json.dumps(scores, indent=2))
