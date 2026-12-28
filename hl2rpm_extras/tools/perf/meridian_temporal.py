#!/usr/bin/env python3
"""Measure the background just uncovered by meridian_temporal.txt.

Accept the hl2rpm subdirectory of each isolated tour. Requires Pillow and
NumPy. The target moves independently of capture startup, so choose samples
by the observed edge of the target, not by matching frame numbers.
"""
from __future__ import annotations

import argparse
import json
from pathlib import Path

import numpy as np
from PIL import Image


def luma(path: Path) -> np.ndarray:
    with Image.open(path) as frame:
        if frame.size != (1280, 720):
            raise ValueError(f"Unexpected temporal test resolution in {path}")
        return np.array(frame.convert("L"))


def trailing_edge(frame: np.ndarray, probe: str) -> int | None:
    # The drum has a dark, solid centre. On the fence, track the two
    # vertical uprights even when one is silhouetted against the pine.
    mask = (frame[207:333] < 55).mean(axis=0) > 0.83
    mask[:400] = False
    x = np.flatnonzero(mask)
    groups = [g for g in np.split(x, np.flatnonzero(np.diff(x) > 1) + 1) if len(g) > 1]
    if probe == "drum":
        bar = max(groups, key=len, default=[])
        return int(bar[0]) if len(bar) >= 85 else None
    if probe != "wire":
        raise ValueError(probe)
    groups = [g for g in groups if g[0] > 450]
    if len(groups) < 2:
        return None
    right = groups[-1][-1]
    # The frame is slightly angled. Its width changes across the sweep.
    # Both inner and outer rims can be dark. Only the outer one uncovers
    # new background, so choose the leftmost plausible member of the pair.
    return next((int(g[0]) for g in groups[:-1] if 190 <= right - g[0] <= 226), None)


def summary(run: Path, probe: str) -> dict:
    ref = luma(run / "screenshots/ep2_outland_070000.jpg").astype(np.int16)
    sample = []
    for i in range(6, 78, 2):
        image = luma(run / f"mdn_{probe}{i:04d}.tga")
        edge = trailing_edge(image, probe)
        if edge is None or not 646 <= edge <= 769:
            continue
        band = np.s_[199:352, edge-32:edge-16]
        diff = np.abs(image[band] - ref[band])
        sample.append((edge, diff.mean(), np.count_nonzero(diff > 80)))
    if len(sample) < 8 or np.ptp(np.array(sample)[:, 0]) < (70 if probe == "wire" else 90):
        raise ValueError(f"Missing or incomplete {probe} sweep in {run}")
    a = np.array(sample)
    return dict(frames=len(a), pixels=16*153, mae=round(a[:, 1].mean(), 3),
                mean_over_80=round(a[:, 2].mean(), 3),
                median_over_80=float(np.median(a[:, 2])))


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("run", type=Path, nargs="+")
    args = parser.parse_args()
    for run in args.run:
        values = {key: summary(run, key) for key in ("drum", "wire")}
        print(json.dumps(dict(path=str(run), **values), indent=2))


if __name__ == "__main__":
    main()
