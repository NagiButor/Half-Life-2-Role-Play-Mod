"""Measure contrast and halo errors during pure camera rotation on ep2_outland_07.

Record meridian_pan.txt at 1920x1080 with profile 960m and --timing-only.
Requires numpy and opencv-python-headless. The TGA pass is not a speed test.
"""

import argparse
import json
from pathlib import Path
import re

from meridian_flicker import read_luma

CLIPS = {"fir": (3, 0), "slow": (5, 1.5), "sweep": (7, 5.5)}
REGIONS = {"tips": (285, 89, 995, 528), "twigs": (1256, 91, 1556, 518), "grass": (680, 422, 1227, 692)}


def validate_run(meta, log):
    if (meta["map"], meta["mode"], meta["width"], meta["height"], meta["fov_desired"]) != (
            "ep2_outland_07", "960m", 1920, 1080, 90):
        raise ValueError("Expected ep2_outland_07, 960m, 1920x1080, fov_desired 90")
    for name, (step, speed) in CLIPS.items():
        if len(meta["steps"]) < step or meta["steps"][step - 1]["label"] != name:
            raise ValueError(f"Missing clip {name}")
        poses = re.findall(rf'(?<!\S)\[tour-spin\] step={step} sample=(\d+) fps=60 yaw=([-\d.]+)', log)
        if (len(poses) < 2 or poses[0][0] != "0" or int(poses[-1][0]) < 74 or
                any(abs(float(yaw) - 160 - int(n) * speed / 60) > .005 for n, yaw in poses)):
            raise ValueError(f"Missing or incorrect camera track in {name}")


def analyse(run):
    import cv2 as cv
    import numpy as np

    game = run / "hl2rpm"
    validate_run(json.loads((run / "summary.json").read_bytes()),
                 (game / "console.log").read_text(encoding="utf-8", errors="replace"))
    cv.setNumThreads(1)
    paths = {key: sorted(game.glob(f"mdn_{key}[0-9][0-9][0-9][0-9].tga")) for key in CLIPS}
    if any(len(files) < 74 for files in paths.values()):
        raise ValueError("Expected at least 74 frames per clip")

    def load(key, index):
        return read_luma(paths[key][index], index, (0, 0, 1920, 1080))

    def camera(yaw):
        cp, sp = np.cos(np.deg2rad(-6)), np.sin(np.deg2rad(-6))
        c, s = np.cos(np.deg2rad(yaw)), np.sin(np.deg2rad(yaw))
        return np.array([[s, -c, 0], [-c*sp, -s*sp, -cp], [c*cp, s*cp, -sp]])

    # Perspective rotation at fixed pitch and 4:3 FOV 90.
    k = np.array([[720., 0, 959.5], [0, 720., 539.5], [0, 0, 1.]])
    inv = np.linalg.inv(k)

    def register(y, angle):
        transform = k @ camera(0) @ camera(angle).T @ inv
        return cv.warpPerspective(y, transform, (1920, 1080), flags=cv.INTER_CUBIC)

    def highpass(y):
        return y - cv.GaussianBlur(y, (7, 7), 1.2)

    reference = sum(load("fir", j) for j in range(43, 59)) / 16
    detail = highpass(reference)
    results = {}
    for name, (_, speed) in CLIPS.items():
        if not speed:
            continue
        # startmovie can start one or two frames before the rotation.
        # Locate the pre-roll once. Never fit each frame independently.
        mid = load(name, 43)
        centre = np.s_[138:522, 221:1498]
        errors = [np.abs(register(mid, speed*(43+n)/60)[centre] - reference[centre]).mean()
                  for n in range(-5, 6)]
        lead = int(np.argmin(errors)) - 5
        if abs(lead) > 3 or min(errors) > 12:
            raise ValueError(f"Camera alignment failed in {name}")
        samples = {key: [] for key in REGIONS}
        for i in (13, 19, 24, 29, 35, 37, 46, 49, 55, 62, 68, 73):
            y = register(load(name, i), speed * (i + lead) / 60)
            hp = highpass(y)
            for key, (x, t, r, b) in REGIONS.items():
                area = np.s_[t:b, x:r]
                mask = np.abs(detail[area]) > 10
                if mask.mean() < .05:
                    raise ValueError(f"Too few reference edges in {key}")
                ref, current = detail[area][mask], hp[area][mask]
                contrast = np.mean(np.abs(current)) / np.mean(np.abs(ref))
                overshoot = np.mean(np.sign(ref) * (current - ref) > 12)
                samples[key].append([contrast, np.mean(np.abs(ref - current)), overshoot])
        results[name] = {}
        for key, values in samples.items():
            contrast, error, over = np.mean(values, axis=0)
            results[name][key] = dict(contrast=round(float(contrast), 4),
                                      error=round(float(error), 3), overshoot_pct=round(100*float(over), 2))
    return results


def verify(results):
    for name in ("slow", "sweep"):
        for key in REGIONS:
            item = results[name][key]
            if (not .60 < item["contrast"] < .95 or item["overshoot_pct"] > 10 or
                    item["error"] > 25):
                raise ValueError(f"Check blur or overshoot in {name}/{key}")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("run", type=Path)
    metrics = analyse(parser.parse_args().run)
    print(json.dumps(metrics, indent=2))
    verify(metrics)
