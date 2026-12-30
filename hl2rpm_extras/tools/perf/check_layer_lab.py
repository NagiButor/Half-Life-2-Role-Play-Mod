"""Image tests for real, mounted late-pass materials in rpm_lab_layers.

A difference is always measured against the same direction and the same
weather, with those emitters disabled. A dark or missing effect cannot pass
by producing a conveniently invisible far sample. Inspect PCF motion,
lighting and the full frames separately.
"""
import argparse
import json
from pathlib import Path
import re

import numpy as np
from PIL import Image

TOUR = Path(__file__).with_name("meridian_layers.txt")
STEPS = tuple(re.findall(r"\becho BENCH_(\w+)", TOUR.read_text(encoding="utf-8")))
# 1280 x 720, FOV 90. Angular sizes are held fixed across the two banks.
REGIONS = {
    "sprite": (632, 190, 648, 204),
    "beam": (375, 239, 902, 262),
    "steam": (402, 325, 456, 423),
    "stack": (830, 456, 891, 503),
}


def load(root):
    root = root.resolve()
    if not (root / "summary.json").exists():
        reports = list(root.glob("*/summary.json"))
        if len(reports) != 1:
            raise ValueError("Point to a single meridian.py run")
        root = reports[0].parent
    info = json.loads((root / "summary.json").read_text(encoding="utf-8"))
    if (info.get("map") != "rpm_lab_layers" or info.get("fov_desired") != 90
            or info.get("mode") != "960m" or info.get("backbuffer") != [1280, 720]
            or info.get("frame") != [960, 540]
            or tuple(s["label"] for s in info["steps"]) != STEPS
            or len(info["images"]) != len(STEPS) or len(set(info["images"])) != len(STEPS)):
        raise ValueError("Expected a 1280 x 720 960m meridian_layers run at FOV 90")
    views = {}
    for name, path in zip(STEPS, info["images"]):
        image = (root / path.replace("\\", "/")).resolve()
        if not image.is_relative_to(root):
            raise ValueError("Image outside the run")
        with Image.open(image) as src:
            if src.size != (1280, 720):
                raise ValueError("Unexpected capture dimensions")
            views[name] = np.asarray(src.convert("L"), dtype=np.float32)
    return views


def sample(view, region):
    x, y, x1, y1 = REGIONS[region]
    return view[y:y1, x:x1].astype(np.float32)


def measure(views):
    # Subtract before taking the absolute value: smoke may be lighter
    # or darker than its background. Use the brightest scanline of the
    # beam to tolerate an AA sample landing either side of its axis.
    results = {}
    for name, base in (("nearoff", "nearbaseoff"), ("faroff", "farbaseoff"),
                       ("near", "nearbase"), ("far", "nofx")):
        values = {}
        for key in REGIONS:
            diff = sample(views[name], key) - sample(views[base], key)
            signal = diff.mean(axis=1).max() if key == "beam" else np.abs(diff).mean()
            values[key] = round(float(signal), 2)
        results[name] = values
    for name in ("night", "midnight"):
        values = {key: round(float(sample(views[name], key).mean()), 2) for key in REGIONS}
        values["wall"] = round(float(views[name][315:345, 740:773].mean()), 2)
        results[name] = values
    return results


def check(results):
    failures = []
    for key in REGIONS:
        for bank in ("nearoff", "faroff"):
            if results[bank][key] < 9:
                failures.append(f"{key} missing in {bank}")
    for key in ("sprite", "beam"):
        near, far = results["near"][key], results["far"][key]
        if not (0.7 < far < near and 3.5 < near < results["nearoff"][key] * 0.79):
            failures.append(f"{key} is missing or has inconsistent attenuation")
    if results["far"]["steam"] > 16 or results["far"]["stack"] > 18:
        failures.append("Distant particles stand out in dense fog")
    if results["near"]["stack"] < 12 or results["far"]["stack"] >= results["near"]["stack"]:
        failures.append("Stack depth response is not visible")
    for bank in ("night", "midnight"):
        v = results[bank]
        if not 7 < v["stack"] - v["wall"] < 78:
            failures.append(f"Unlit smoke missing or overbright in {bank}")
        for key in ("beam", "sprite"):
            if v[key] - v["wall"] < 9:
                failures.append(f"Emitter {key} missing in {bank}")
    return failures


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("run", type=Path)
    values = measure(load(parser.parse_args().run))
    print(json.dumps(values, indent=2))
    errors = check(values)
    if errors:
        raise SystemExit("\n".join(errors))
