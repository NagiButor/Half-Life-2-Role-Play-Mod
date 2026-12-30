"""Compare the matched sky / world panels from make_air_lab.py.

Unlike a screenshot hash, these readings tolerate some noise, baked light
and exposure differences. For each panel pair measure the change in
contrast relative to that same pair with the weather fog off.
"""
import argparse
import json
from pathlib import Path

import numpy as np
from PIL import Image

STEPS = ("dry", "near", "casters", "merged", "far", "faroff", "bsp", "overcast")


def panels(view):
    if view.shape != (720, 1280):
        raise ValueError("Panel coordinates require a 1280 by 720 capture")
    # Above the frame, below the upper edge of the more distant panels.
    a, b, c, d = (float(view[252:268, x-14:x+14].mean()) for x in (448, 557, 723, 832))
    return a-b, d-c


def measure(views):
    contrast = {name: panels(views[name]) for name in STEPS}
    if min(*contrast["dry"], *contrast["faroff"]) < 30:
        raise ValueError("Control panels missing, obscured or underexposed")
    results = {}
    for key in ("near", "casters", "merged", "far", "bsp", "overcast"):
        control = "faroff" if key == "far" else "dry"
        sky, world = (x / y for x, y in zip(contrast[key], contrast[control]))
        if key == "far":  # Reverse heading exchanges the sides.
            sky, world = world, sky
        results[key] = [round(sky, 3), round(world, 3)]
    return results


def read(root):
    root = root.resolve()
    if not (root / "summary.json").exists():
        reports = list(root.glob("*/summary.json"))
        if len(reports) != 1:
            raise ValueError("Expected a single run")
        root = reports[0].parent
    info = json.loads((root / "summary.json").read_text(encoding="utf-8"))
    if (info["map"] not in ("rpm_lab_air1", "rpm_lab_air16")
            or info["fov_desired"] != 90 or info["mode"] != "960m"
            or tuple(row["label"] for row in info["steps"]) != STEPS
            or len(info["images"]) != len(STEPS) or len(set(info["images"])) != len(STEPS)):
        raise ValueError("Expected a 960m meridian_air_lab image tour at FOV 90")
    planes = {}
    for label, image in zip(STEPS, info["images"]):
        path = (root / image.replace("\\", "/")).resolve()
        if not path.is_relative_to(root):
            raise ValueError(f"Unexpected capture path for {label}")
        with Image.open(path) as src:
            planes[label] = np.asarray(src.convert("L"))
    return measure(planes)


def check(results):
    failures = []
    for key, (sky, world) in results.items():
        if abs(sky - world) > .09:
            failures.append(f"{key} differs between layers")
    if not all(.08 < value < .55 for value in results["near"]):
        failures.append("Expected partial attenuation on the near panels")
    for key in ("casters", "merged"):
        if any(abs(a-b) > .04 for a, b in zip(results["near"], results[key])):
            failures.append(f"{key} changed extinction")
    return failures


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("run", type=Path)
    params = parser.parse_args()
    values = read(params.run)
    print(json.dumps({"order": ["sky", "world"], "contrast_ratio": values}, indent=2))
    errors = check(values)
    if errors:
        raise SystemExit("\n".join(errors))
