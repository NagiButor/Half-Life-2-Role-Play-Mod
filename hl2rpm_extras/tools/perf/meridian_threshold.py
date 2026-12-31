"""Check the real view path and near/far wall brightness in meridian_threshold.txt.

Keep the field at the end of the passage and its animated particles out of the
wall sample. A different NPC or prop in the band invalidates the comparison.
"""
import argparse
import json
from pathlib import Path
import re

import numpy as np
from PIL import Image


def validate_path(log):
    # The threaded console sometimes writes the two parts of getpos
    # in reverse order, leaving BENCH_* after the position.
    log = re.sub(r"(?m)^(setang [-\d. ]+)\n(setpos [-\d. ]+;)(?=BENCH_|$)", r"\2\1\n", log)
    poses = re.findall(
        r"(?m)^setpos ([-\d.]+) ([-\d.]+) ([-\d.]+);setang ([-\d.]+) ([-\d.]+) ([-\d.]+)\s*$",
        log,
    )
    if len(poses) != 5:
        raise ValueError("Incomplete crossing")
    # Releasing a key leaves about 20 HU of braking travel. getpos shares
    # its command buffer with setpos, so BENCH_reverse prints the settled
    # position at the entrance. BENCH_land checks the wall camera.
    targets = (-270, -541, -291, -270, -355)
    for i, (pos, y) in enumerate(zip(poses, targets)):
        target = [-1856, y, 64, 2 if i == 4 else 0, -90, 0]
        if not np.allclose(np.array(pos, dtype=float), target,
                           atol=[1., 5., 1., .1, .1, .1], rtol=0):
            raise ValueError(f"Bad approach or return position {pos}")
    return [round(float(p[1]), 2) for p in poses]


def band(image):
    h, w = image.shape
    if (w, h) not in ((1280, 720), (1920, 1080)):
        raise ValueError("Invalid wall capture size")
    l, r, t, b = np.rint(np.array([50, 793, 474, 559]) * (w / 1920)).astype(int)
    return np.array([chunk.mean() for chunk in np.array_split(image[t:b, l:r], 11, axis=1)])


def report(run):
    if not (run / "summary.json").is_file():
        (run,) = (p.parent for p in run.glob("*/summary.json"))
    meta = json.loads((run / "summary.json").read_bytes())
    if (meta.get("map") != "d1_trainstation_02" or meta.get("fov_desired") != 90
            or meta.get("mode") != "960m"):
        raise ValueError("Expected d1_trainstation_02 at 90 degrees using 960m")
    folder = run / "hl2rpm"
    path = validate_path((folder / "console.log").read_text(errors="replace"))
    for direction in ("enter", "leave"):
        for i in range(165):
            if not (folder / f"mdn_{direction}{i:04d}.tga").is_file():
                raise ValueError(f"Incomplete {direction} video")
    photos = {s["label"]: run / p for s, p in zip(meta["steps"], meta["images"])}
    values = {}
    for name in ("reverse", "land"):
        with Image.open(photos[name]) as pic:
            values[name] = band(np.asarray(pic.convert("L")))
    wall = values["reverse"]
    if np.max(values["land"]) > 14 or np.median(wall) < 38:
        raise ValueError("Check for a blocked wall band or missing fog")
    return {"eye_y": path, "wall": wall.round(1).tolist(),
            "rolloff": round(float(wall.max() - wall[-1]), 1)}


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("run", type=Path, nargs="+")
    for root in parser.parse_args().run:
        print(root, json.dumps(report(root)))
