"""Compare low-frequency variation on a chain-link fence and a shaft in the EP2 barn.

Use meridian_chainlink.txt with profile 960m at 1280x720 and --timing-only.
This needs numpy and opencv-python-headless. Movie writes block rendering.
Do not use timing results from this fixture as a performance benchmark.
"""

import argparse
import json
from pathlib import Path
import re

from meridian_flicker import read_luma

SIZE = (1280, 720)
CLIPS = {"hold": 0, "pan": 4, "turn": 19}
PASSES = ("single", "layers")
AREAS = {"mesh": (4, 258, 144, 369), "beam": (429, 213, 748, 378)}


def validate_run(meta, log):
    if (meta["map"], meta["mode"], meta["width"], meta["height"], meta["fov_desired"]) != (
            "ep2_outland_07", "960m", *SIZE, 90):
        raise ValueError("Expected ep2_outland_07, 960m, 1280x720, FOV 90")
    for phase, name in enumerate(PASSES):
        for i, (clip, rate) in enumerate(CLIPS.items()):
            step = 3 + i * 2 + phase * 6
            label = name + "_" + clip
            if len(meta["steps"]) < step or meta["steps"][step - 1]["label"] != label:
                raise ValueError(f"Expected {label} at step {step}")
            samples = re.findall(rf'(?<!\S)\[tour-spin\] step={step} sample=(\d+) fps=60 yaw=([-\d.]+)', log)
            if (not samples or int(samples[0][0]) != 0 or int(samples[-1][0]) < 64 or
                    any(abs(float(yaw) - int(tick) * rate / 60.) > .005 for tick, yaw in samples)):
                raise ValueError(f"Unexpected angular speed in {label}")


def measure(folder, name):
    import cv2 as cv
    import numpy as np

    cv.setNumThreads(1)
    # Source's horizontal FOV is specified at 4:3. All three clips have
    # zero pitch, fixed origin and square pixels.
    k = np.array([[480., 0, 639.5], [0, 480., 359.5], [0, 0, 1.]])
    inv = np.linalg.inv(k)
    paths = {key: sorted(folder.glob(f"mdn_{name}_{key}[0-9][0-9][0-9][0-9].tga")) for key in CLIPS}
    if any(len(files) < 65 for files in paths.values()):
        raise ValueError(f"Incomplete TGA sequence for {name}")

    def load(key, i):
        return read_luma(paths[key][i], i, (0, 0, *SIZE), SIZE)

    def register(frame, angle):
        if not angle:
            return frame
        c, s = np.cos(np.deg2rad(angle)), np.sin(np.deg2rad(angle))
        rotation = np.array([[c, 0, -s], [0, 1., 0], [s, 0, c]])
        return cv.warpPerspective(frame, k @ rotation @ inv, SIZE, flags=cv.INTER_CUBIC)

    reference = sum(load("hold", i) for i in range(39, 65)) / 26
    result = {}
    for key, speed in CLIPS.items():
        # startmovie can write one or two frames before the camera moves.
        # Estimate the delay once from a large crop outside the measured fence.
        lead = 0
        if speed:
            centre = np.s_[102:597, 106:836]
            frame = load(key, 43)
            errors = [np.abs(register(frame, speed * (43 + j) / 60.)[centre] - reference[centre]).mean()
                      for j in range(-4, 5)]
            lead = int(np.argmin(errors)) - 4
            if abs(lead) > 3 or min(errors) > 10:
                raise ValueError(f"Camera alignment failed for {key}")
        samples = {area: [] for area in AREAS}
        for i in range(10, 65):
            y = register(load(key, i), speed * (i + lead) / 60.)
            # Suppress the pixel-scale mesh itself. The reported values
            # describe larger patches of missing light and shimmer.
            y = cv.GaussianBlur(y, (9, 9), 1.85)
            for area, (x, t, r, b) in AREAS.items():
                samples[area].append(y[t:b, x:r].copy())
        result[key] = {}
        for area, values in samples.items():
            sigma = np.std(values, axis=0)
            result[key][area] = dict(mean=round(float(sigma.mean()), 3),
                                     p95=round(float(np.percentile(sigma, 95)), 3))
    return result


def analyse(root):
    game = root / "hl2rpm"
    validate_run(json.loads((root / "summary.json").read_bytes()),
                 (game / "console.log").read_text(encoding="utf-8", errors="replace"))
    return {mode: measure(game, mode) for mode in PASSES}


def check(metrics):
    # Leave headroom for phase alignment and driver differences.
    for mode, limits in (("single", (1.1, 2., 3.8)), ("layers", (.6, 1.6, 3.4))):
        for clip, limit in zip(CLIPS, limits):
            if metrics[mode][clip]["mesh"]["mean"] > limit:
                raise ValueError(f"Check lost light on the wire fence in {mode}/{clip}")
            if mode == "layers" and metrics[mode][clip]["beam"]["mean"] > .55:
                raise ValueError(f"Check shaft stability in {clip}")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("run", type=Path)
    data = analyse(parser.parse_args().run)
    print(json.dumps(data, indent=2))
    check(data)
