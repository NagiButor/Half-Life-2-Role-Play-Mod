"""Check the middle window in d3_c17_06a with meridian_shatter.txt.

Measure only the glass. Neither the platform wall nor the lamp to the
right should participate in the three window readings. Repeat the real
shot from both sides and inspect the moving edges after this check.
"""
import argparse
import csv
import json
from pathlib import Path

import numpy as np
from PIL import Image


def windows(a):
    return [round(float(a[516:567, x:x + 145].mean()), 2) for x in (600, 883, 1170)]


def offset(row):
    left, middle, right = row
    return round(middle - .5 * (left + right), 2)


def hole(a):
    # In this reverse view the opening exposes the dark corridor beyond.
    # Impact position is fixed. Edge styles vary between launches.
    return int(np.count_nonzero(a[436:575, 846:994] < 3))


def inspect(record):
    if not (record / "summary.json").is_file():
        (summary,) = record.glob("*/summary.json")
        record = summary.parent
    info = json.loads((record / "summary.json").read_text(encoding="utf-8"))
    if (info.get("map") != "d3_c17_06a" or info.get("mode") != "960m"
            or info.get("fov_desired") != 90 or info.get("backbuffer") != [1920, 1080]
            or len(info["steps"]) != len(info["images"])):
        raise ValueError("Expected d3_c17_06a with FOV 90 on 960m, 1920x1080")

    paths = {s["label"]: record / p for s, p in zip(info["steps"], info["images"])}

    def view(k):
        with Image.open(paths[k]) as picture:
            if picture.size != (1920, 1080):
                raise ValueError(f"Unexpected dimensions at {k}")
            return np.asarray(picture.convert("L"))

    # This export is taken after impact. Check the material patch,
    # the shader and the proxy's most recently bound edge texture.
    export = record / "hl2rpm/logs/meridian/separate.tsv"
    with export.open(encoding="utf-8-sig", errors="replace") as f:
        row, = [r for r in csv.DictReader(f, delimiter="\t")
                if "/glass/glasswindowbreak070b_" in r["material"].lower()]
    keys = ("platform", "broke", "nofog", "grey", "lamps", "wet")
    rows = {k: windows(view(k)) for k in keys}
    return {"windows": rows, "offset": {k: offset(x) for k, x in rows.items()},
            "dark_pixels": [hole(view(k)) for k in ("reverse", "shards")],
            "shader": row["shader"], "proxy": row["proxy"], "base": row["base"]}


def verify(data):
    if (data["shader"] != "DEFERRED_GLASS" or data["proxy"] != "1"
            or not data["base"].lower().startswith("models/brokenglass/glassbroken_")):
        raise ValueError("Lost the cracked pane, patch include or BreakableSurface proxy")
    clear, broken = data["dark_pixels"]
    if clear > 90 or not 700 < broken < 4000:
        raise ValueError("Impact missing, opaque rectangle, or incorrect reverse camera")
    rows = data["windows"]
    if min(rows["platform"]) < 8 or min(rows["grey"]) < 18:
        raise ValueError("Unexpected lighting or exposure at the platform")
    for k, bounds in (("broke", 5), ("grey", 4), ("wet", 5), ("lamps", 1.5)):
        if abs(data["offset"][k]) > bounds:
            raise ValueError(f"Middle window separates from its neighbours at {k}")


if __name__ == "__main__":
    cli = argparse.ArgumentParser(description=__doc__)
    cli.add_argument("run", type=Path)
    cli.add_argument("--reference", action="store_true", help="Print the old path without acceptance limits")
    args = cli.parse_args()
    result = inspect(args.run)
    print(json.dumps(result, indent=2))
    if not args.reference:
        verify(result)
