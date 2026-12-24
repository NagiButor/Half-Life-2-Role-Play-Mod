"""Check stationary TAA on subpixel foliage and the four viewport edges.

Use meridian_convergence.txt at 1920x1080 on the 960M profile. Requires
numpy and opencv-python-headless. startmovie results are not FPS tests.
"""

import argparse
import json
from pathlib import Path
import re

from meridian_flicker import read_luma

CLIPS = {"zero": (3, 160), "plain": (5, 160), "border": (7, 22)}
REGIONS = dict(tips=(129, 62, 1190, 515), base=(222, 518, 1199, 751), twigs=(1241, 142, 1806, 609))


def validate_run(meta, log, route):
    if (meta["map"], meta["mode"], meta["width"], meta["height"], meta["fov_desired"]) != (
            "ep2_outland_07", "960m", 1920, 1080, 90):
        raise ValueError("Expected ep2_outland_07, 960m, 1920x1080, fov_desired 90")
    # The runner stores the effective route without comments and prefixes
    # the first step with profiler settings. Check it against this fixture.
    reference = Path(__file__).with_suffix(".txt").read_text(encoding="utf-8")
    commands = [line for line in reference.splitlines() if line and not line.startswith("#")]
    if not route.strip().endswith("\n".join(commands)[1:]):
        raise ValueError("Expected meridian_convergence.txt with wind deformation disabled")
    for clip, (step, angle) in CLIPS.items():
        if len(meta["steps"]) < step or meta["steps"][step - 1]["label"] != clip:
            raise ValueError(f"Missing clip {clip}")
        poses = re.findall(rf'(?<!\S)\[tour-spin\] step={step} sample=(\d+) fps=60 yaw=([-\d.]+)', log)
        if (len(poses) < 2 or poses[0][0] != "0" or int(poses[-1][0]) < 74
                or any(abs(float(yaw) - angle) > .001 for _, yaw in poses)):
            raise ValueError(f"Missing or moving camera in {clip}")


def measure(paths, border):
    import cv2 as cv
    import numpy as np

    if len(paths) < 74:
        raise ValueError("Need at least 74 TGA frames per clip")
    cv.setNumThreads(1)
    samples = {name: [] for name in REGIONS}
    perimeter = []
    flashes = dict.fromkeys(REGIONS, 0)
    jumps = {k: np.zeros((b-t, r-x), dtype=bool) for k, (x, t, r, b) in REGIONS.items()}
    before = None
    previous = None
    for i, path in enumerate(paths[10:74], 10):
        frame = read_luma(path, i, (0, 0, 1920, 1080))
        if border:
            perimeter.append(np.concatenate((frame[0], frame[-1], frame[1:-1, 0], frame[1:-1, -1])))
            continue
        if previous is not None:
            delta = np.abs(frame - previous)
            detail = np.abs(frame - cv.GaussianBlur(frame, (7, 7), 1.))
            for key, (l, t, r, b) in REGIONS.items():
                area = np.s_[t:b, l:r]
                jumps[key] |= delta[area] > 40
                if before is not None:
                    # Require both neighbours to differ in the same direction.
                    # A single transition or a monotonic fade is not a flash.
                    outlier = (previous[area] < np.minimum(before[area], frame[area]) - 80) | (
                        previous[area] > np.maximum(before[area], frame[area]) + 80)
                    flashes[key] += int(np.count_nonzero(outlier))
                samples[key].append([delta[area].mean(), detail[area].mean(), frame[area].mean()])
        before, previous = previous, frame
    if border:
        delta = np.abs(np.diff(perimeter, axis=0))
        return dict(delta=round(float(delta.mean()), 4), p999=float(np.percentile(delta, 99.9)),
                    peak=float(delta.max()), flashes=int(np.sum(delta.max(axis=0) > 20)))
    result = {}
    for key, values in samples.items():
        delta, detail, luma = np.mean(values, axis=0)
        result[key] = dict(delta=round(float(delta), 4), detail=round(float(detail), 4),
                           luma=round(float(luma), 3), flashes=flashes[key],
                           jumps_pct=round(float(jumps[key].mean()) * 100, 4))
    return result


def verify(results):
    # A zero vector and no vector should converge at the same rate.
    # Guard against a false improvement from blurring or a black frame.
    for key in REGIONS:
        a, b = (results[mode][key] for mode in ("zero", "plain"))
        if min(a["detail"], b["detail"]) < 3 or abs(a["detail"] / b["detail"] - 1) > .03:
            raise ValueError(f"Stationary detail changed in {key}")
        if abs(a["luma"] - b["luma"]) > 1 or max(a["delta"], b["delta"]) > .40:
            raise ValueError(f"Exposure or temporal stability changed in {key}")
        if max(a["flashes"], b["flashes"]) > 8:
            raise ValueError(f"Isolated foliage flashes in {key}")
        if max(a["jumps_pct"], b["jumps_pct"]) > .42:
            raise ValueError(f"Repeated foliage jumps in {key}")
        if abs(a["delta"] - b["delta"]) > .035:
            raise ValueError(f"Zero motion invalidates history in {key}")
    edge = results["border"]
    if edge["delta"] > .35 or edge["p999"] > 16 or edge["flashes"] > 12 or edge["peak"] > 90:
        raise ValueError("Viewport border flicker")


def analyse(run):
    game = run / "hl2rpm"
    validate_run(json.loads((run / "summary.json").read_bytes()),
                 (game / "console.log").read_text(encoding="utf-8", errors="replace"),
                 (game / "cfg" / "meridian.txt").read_text(encoding="utf-8"))
    return {key: measure(sorted(game.glob(f"mdn_{key}[0-9][0-9][0-9][0-9].tga")), key == "border")
            for key in CLIPS}


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("run", type=Path)
    results = analyse(parser.parse_args().run)
    print(json.dumps(results, indent=2))
    verify(results)
