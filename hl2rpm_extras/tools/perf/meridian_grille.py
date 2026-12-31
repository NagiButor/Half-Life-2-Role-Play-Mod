"""Atmosphere and coverage on the station's lightmapped, blended ironwork.

Use meridian_grille.txt with the 1080p 960m profile. Compare static regions
of an identical projection. Always inspect the near view and wet pass too.
"""
import argparse
import csv
import json
from pathlib import Path

import numpy as np
from PIL import Image


def regions(image):
    if image.shape != (1080, 1920):
        raise ValueError("Expected 1920x1080 at FOV 90")
    bars = np.concatenate([image[663:691, 705:818].ravel(),
                           image[674:707, 953:1137].ravel()])
    stone = np.concatenate([image[662:695, 682:692].ravel(),
                            image[663:695, 836:845].ravel(),
                            image[663:705, 1153:1165].ravel()])
    return bars.astype(np.float32), stone.astype(np.float32)


def score(frame, hidden):
    """Compare two static spans to the same pixels with translucent world faces hidden."""
    bars, stone = regions(frame)
    clean, posts = regions(hidden)
    # A changed pose or exposure invalidates this control. The smallest
    # post is ten pixels wide. Leave the shifting tree out of the reference.
    drift = float(np.median(np.abs(stone - posts)))
    if drift > 8:
        raise ValueError("Control has different lighting or pose on the stationary posts")
    loss = clean - bars
    return {
        "stone_p01": round(float(np.percentile(stone, 1)), 2),
        "iron_p01": round(float(np.percentile(bars, 1)), 2),
        "iron_shadow_p99": round(float(np.percentile(loss, 99)), 2),
        "dark_pixels": int((loss > 48).sum()),
        "post_drift": round(drift, 2),
    }


def report(directory):
    if not (directory / "summary.json").is_file():
        (summary,) = directory.glob("*/summary.json")
        directory = summary.parent
    meta = json.loads((directory / "summary.json").read_text(encoding="utf-8"))
    if (meta["map"] != "d1_trainstation_02" or meta["mode"] != "960m" or
            meta["fov_desired"] != 90 or meta["backbuffer"] != [1920, 1080]):
        raise ValueError("Expected the 960m station route at 1080p, FOV 90")
    files = {step["label"]: directory / path for step, path in zip(meta["steps"], meta["images"])}
    for name in ("clear", "dark", "fog"):
        for suffix in ("", "eye", "near", "gate", "line", "control"):
            if not files[name + suffix].is_file():
                raise ValueError("Missing station view")
    for label in ("fogbase", "fogmain", "norope", "rain", "wet", "snow"):
        if not files[label].is_file():
            raise ValueError("Missing control or weather view")

    def read(key):
        with Image.open(files[key]) as source:
            return np.asarray(source.convert("L"))

    result = {}
    for name in ("clear", "dark", "fog"):
        result[name] = score(read(name), read(name+"control"))
    source = directory / "hl2rpm/logs/meridian/separate.tsv"
    with source.open(encoding="latin1") as stream:
        rows = csv.reader(stream, delimiter="\t")
        (result["shader"],) = [fields[1] for fields in rows if fields and
                               fields[0].lower() == "metal/metalfence001a"]
    return result


def check(report):
    """Reject missing ironwork as well as the old near-black silhouette."""
    if report["shader"].lower() != "deferred_brush":
        raise ValueError("Expected the deferred blended brush path")
    if report["clear"]["iron_shadow_p99"] < 30:
        raise ValueError("No clear-day coverage on the railing")
    fog = report["fog"]
    if fog["stone_p01"] < 90 or fog["iron_p01"] < .73 * fog["stone_p01"]:
        raise ValueError("Check the fog preset, awning visibility and rail attenuation")


if __name__ == "__main__":
    cli = argparse.ArgumentParser(description=__doc__)
    cli.add_argument("capture", type=Path, nargs="+")
    cli.add_argument("--check", action="store_true", help="Apply the current 1080p scene checks")
    args = cli.parse_args()
    for root in args.capture:
        values = report(root)
        print(root.name, json.dumps(values))
        if args.check:
            check(values)
