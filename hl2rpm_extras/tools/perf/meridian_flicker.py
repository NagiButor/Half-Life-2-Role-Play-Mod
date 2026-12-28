"""Measure low-frequency frame-to-frame shimmer in the Episode Two barn.

Run on the summary directory of meridian_flicker.txt. Requires numpy and
opencv-python-headless. Raw frame capture is slow. Never time performance
from a startmovie run.
"""

import argparse
import json
from pathlib import Path
import re
import struct

# 1920x1080, 4:3 FOV 90. Work inside the crop so boundary pixels and the
# moving fence at the left do not dominate the figures for the light beams.
CROP = (281, 266, 1610, 932)
REGIONS = dict(centre=(567, 359, 1325, 681), wall=(1328, 339, 1534, 566), floor=(630, 687, 1155, 906))
CLIPS = {"offs": 3, "offm": 5, "ons": 7, "onm": 9}


def validate_run(meta, log):
    if (meta["map"], meta["width"], meta["height"], meta["fov_desired"]) != ("ep2_outland_07", 1920, 1080, 90):
        raise ValueError("Expected ep2_outland_07 at 1920x1080 with fov_desired 90")
    if not re.search(r'^"r_deferred_gi" = "1(?:\.0+)?"', log, re.M):
        raise ValueError("Missing SSGI")
    for clip, step in CLIPS.items():
        if len(meta["steps"]) < step or meta["steps"][step - 1]["label"] != clip:
            raise ValueError(f"Use meridian_flicker.txt, expected clip {clip}")
        spins = re.findall(rf'(?<!\S)\[tour-spin\] step={step} sample=(\d+) fps=60 yaw=([-\d.]+)', log, re.M)
        if len(spins) < 2 or spins[0] != ("0", "0.000000"):
            raise ValueError(f"Missing start or end pose for {clip}")
        frames, yaw = spins[-1]
        expected = (10.5 if clip.endswith("m") else 0) * int(frames) / 60
        if int(frames) < 73 or abs(float(yaw) - expected) > .005:
            raise ValueError(f"Unexpected camera speed or duration in {clip}")


def read_luma(path, index, box, size=(1920, 1080)):
    import cv2 as cv
    import numpy as np

    if not path.stem.endswith(f"{index:04d}"):
        raise ValueError(f"Frame sequence gap at {path.name}")
    width, rows = size
    left, top, right, bottom = box
    if not (0 <= top < bottom <= rows and 0 <= left < right <= width):
        raise ValueError(f"Bad crop {box} for TGA {size}")
    height = bottom - top
    with path.open("rb") as stream:
        header = stream.read(18)
        if (len(header) != 18 or header[:3] != bytes((0, 0, 2)) or
                struct.unpack_from("<HHB", header, 12) != (width, rows, 24) or header[17] & 16):
            raise ValueError(f"Expected uncompressed {width}x{rows} BGR24 TGA in {path.name}")
        y = top if header[17] & 32 else rows - bottom
        stream.seek(18 + y * width * 3)
        pixels = np.frombuffer(stream.read(height * width * 3), np.uint8).reshape(height, width, 3)
        crop = pixels[:, left:right] if header[17] & 32 else pixels[::-1, left:right]
        return cv.cvtColor(crop, cv.COLOR_BGR2GRAY).astype(np.float32)


def measure(paths, moving):
    import cv2 as cv
    import numpy as np

    cv.setNumThreads(1)
    left, top, right, bottom = CROP
    width, height = right - left, bottom - top
    intrinsics = np.array([[720., 0, 959.5 - left], [0, 720., 539.5 - top], [0, 0, 1.]])
    # Rotate both frames to the same halfway pose. A single-sided warp
    # would suppress fine details in just one of the two images.
    angle = np.deg2rad(10.5 / (2 * 60))
    c, s = np.cos(angle), np.sin(angle)
    turn = np.array([[c, 0, s], [0, 1., 0], [-s, 0, c]])
    transforms = [intrinsics @ r @ np.linalg.inv(intrinsics) for r in (turn, turn.T)]

    def warp(frame, i):
        if not moving:
            return frame
        return cv.warpPerspective(frame, transforms[i], (width, height), borderMode=cv.BORDER_REPLICATE)

    def regions(frame):
        return [frame[y-top:b-top, x-left:r-left].mean() for x, y, r, b in REGIONS.values()]

    if len(paths) < 73:
        raise ValueError("Need at least 73 TGA frames per clip")
    levels, changes, unstable = [], [], []
    previous = None
    for index, path in enumerate(paths[18:73], 18):
        frame = read_luma(path, index, CROP)
        levels.append(regions(frame))
        if previous is not None:
            delta = warp(frame, 1) - warp(previous, 0)
            residual = np.abs(cv.GaussianBlur(delta, (13, 13), 2.5))
            changes.append(regions(residual))
            unstable.append(regions(residual > 1.))
        previous = frame
    return {name: dict(luma=round(float(a), 2), delta=round(float(b), 3), over_one_pct=round(float(c)*100, 2))
            for name, a, b, c in zip(REGIONS, np.mean(levels, 0), np.mean(changes, 0), np.mean(unstable, 0))}


def analyse(run):
    game = run / "hl2rpm"
    validate_run(json.loads((run / "summary.json").read_bytes()),
                 (game / "console.log").read_text(encoding="utf-8", errors="replace"))
    return {key: measure(sorted(game.glob(f"mdn_{key}[0-9][0-9][0-9][0-9].tga")), key.endswith("m"))
            for key in CLIPS}


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("run", type=Path)
    args = parser.parse_args()
    print(json.dumps(analyse(args.run), indent=2))
