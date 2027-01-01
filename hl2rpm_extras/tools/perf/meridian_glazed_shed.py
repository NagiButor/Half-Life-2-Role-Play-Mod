"""Measure the daylight in front of the glass below the station clock.

Run meridian.py with meridian_glazed_shed.txt on c27_station (960m,
1920x1080, FOV 90), then pass its run directory to this script. This is
a regression check for a particular view. Also review the ticket counter
shots and play through the hall to check for motion artefacts.
"""
from __future__ import annotations

import argparse
import json
from pathlib import Path

import numpy as np
from PIL import Image


def crop(path):
    with Image.open(path) as img:
        if img.size != (1920, 1080):
            raise ValueError(f"Expected 1920x1080, got {img.size}")
        return np.asarray(img.convert("RGB").crop((920, 0, 1274, 296)), dtype=np.float32)


def measure(lit, cover, off):
    # Debug red identifies the sheltered glass independently of its
    # diffuse texture. Exclude the bright sky, clock face and black void.
    r, g, b = cover.transpose(2, 0, 1)
    pane = (r > 1.6*g) & (r > 1.65*b) & (r > 174)
    shade = off.mean(2)
    sheltered = (shade > 13) & (shade < 68)
    frame = sheltered & ~pane
    gain = lit.mean(2) - shade
    glass = gain[pane & sheltered]
    if glass.size < 3000 or frame.sum() < 30000:
        raise ValueError("Missing glass mask or camera does not match the clock end")
    return dict(samples=glass.size, dark_pane=round(float(np.percentile(glass, 10)), 2),
                median_pane=round(float(np.median(glass)), 2),
                median_frame=round(float(np.median(gain[frame])), 2))


def verify(row):
    # A naive additive pass can make every frame match while still
    # hiding the sign in a white cloud. Test both ends of the response.
    if row["dark_pane"] < 20 or row["median_pane"] < .60*row["median_frame"]:
        raise ValueError("The window erased light between the eye and the pane")
    if not 25 < row["median_frame"] < 110:
        raise ValueError("Shafts missing or excessive forward scattering near sunrise")


def inspect(root):
    info = json.loads((root / "summary.json").read_text(encoding="utf-8"))
    if (info.get("map") != "c27_station" or info.get("mode") != "960m"
            or info.get("fov_desired") != 90 or info.get("backbuffer") != [1920, 1080]
            or len(info["steps"]) != len(info["images"])):
        raise ValueError("Expected the station 960m tour at 1920x1080, FOV 90")
    paths = {s["label"]: root / f for s, f in zip(info["steps"], info["images"])}
    mask = crop(paths["cover"])
    rows = {}
    for on, off in (("lit", "off"), ("return", "clear")):
        rows[on] = measure(crop(paths[on]), mask, crop(paths[off]))
        verify(rows[on])
    return rows


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("run", type=Path)
    print(json.dumps(inspect(parser.parse_args().run), indent=2))
