"""Compare matching West Station photographs from meridian.py."""
from __future__ import annotations

import argparse
from hashlib import sha256
import json
from pathlib import Path
from statistics import mean

from PIL import Image, ImageChops, ImageStat


VIEWS = ("screen", "glass", "piers", "latch", "service", "cross")
SIZE = (1920, 1080)


def read_run(path, mode):
    """Refuse mismatched builds, missing images and ambiguous camera labels."""
    data = json.loads((path / "summary.json").read_bytes())
    if (data["map"], data["mode"], data["width"], data["height"], data["fov_desired"]) != (
            "c27_station", mode, *SIZE, 90):
        raise ValueError(f"{path} requires c27_station in {mode}, 1920x1080, FOV 90")
    steps, images = data["steps"], data["images"]
    if len(steps) != len(images) or len(set(images)) != len(images):
        raise ValueError(f"{path} requires one image per step")
    frames = {}
    for step, name in zip(steps, images):
        label = step["label"]
        if label in frames:
            raise ValueError(f"{path} has duplicate camera {label}")
        f = (path / name.replace("\\", "/")).resolve()
        if not f.is_relative_to(path.resolve()):
            raise ValueError(f"Invalid frame path {f}")
        frames[label] = f
    chosen = {}
    for view in VIEWS:
        # Earlier Forward captures use suffix 0. The common route prints
        # 178 in both modes. The baked gain has no effect in Forward.
        labels = [view + "178"]
        if mode == "forward":
            labels.append(view + "0")
        matches = [frames[k] for k in labels if k in frames]
        if len(matches) != 1:
            raise ValueError(f"{path} requires exactly one picture of {view}")
        with Image.open(matches[0]) as source:
            if source.size != SIZE:
                raise ValueError(f"Unexpected image size at {matches[0]}")
            chosen[view] = (source.convert("RGB").resize((480, 270), Image.Resampling.BOX)
                            .convert("L").crop((14, 14, 466, 255)))
    bsp = path / "hl2rpm" / "maps" / "c27_station.bsp"
    return sha256(bsp.read_bytes()).hexdigest(), chosen


def measure(reference, sample):
    ref_hash, ref = read_run(reference, "forward")
    run_hash, run = read_run(sample, "960m")
    if ref_hash != run_hash:
        raise ValueError("Station BSP mismatch")
    result = {}
    for view in VIEWS:
        a, b = ref[view], run[view]
        diff = ImageChops.difference(a, b)
        result[view] = tuple(ImageStat.Stat(im).mean[0] for im in (a, b, diff))
    return result


def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument("forward", type=Path, help="Forward run containing summary.json")
    p.add_argument("samples", type=Path, nargs="+", help="One or more 960m runs")
    args = p.parse_args()
    for folder in args.samples:
        scores = measure(args.forward, folder)
        print(folder.name)
        print("view             Forward   Deferred   mean |delta|")
        for k, (a, b, d) in scores.items():
            print(f"{k:15} {a:8.2f}   {b:8.2f}       {d:8.2f}")
        print("mean            " + "   ".join(f"{mean(col):8.2f}" for col in zip(*scores.values())))


if __name__ == "__main__":
    main()
