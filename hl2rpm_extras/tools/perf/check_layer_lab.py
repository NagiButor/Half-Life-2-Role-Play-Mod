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
    "stack": (824, 325, 878, 423),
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


def check_card(on, off, key):
    """Measure the visibility of a plume and of the seam through it."""
    a, b = sample(on, key), sample(off, key)
    # Skip the central seam and any ringing from the upscaler.
    def halves(pixels):
        return pixels[:, :20].mean(), pixels[:, -20:].mean()
    left, right = halves(a)
    high, low = sorted(halves(b), reverse=True)
    return dict(signal=round(float(np.abs(a - b).mean()), 2),
                background=round(float(high - low), 2),
                low=round(float(low), 2), high=round(float(high), 2),
                residual=round(float(abs(left - right)), 2),
                level=round(float(a.mean()), 2))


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
    for name, base in (("night", "nightbase"), ("midnight", "midbase")):
        values = {key: check_card(views[name], views[base], key) for key in ("stack", "steam")}
        for key in ("beam", "sprite"):
            signal = sample(views[name], key) - sample(views[base], key)
            values[key] = round(float(signal.mean()), 2)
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
    # Each emitter has its own incident light and local background.
    # Compare fogged contrast with that bank in still air.
    for key in ("steam", "stack"):
        near = results["near"][key]
        far = results["far"][key]
        near_ratio = near / max(results["nearoff"][key], 1)
        far_ratio = far / max(results["faroff"][key], 1)
        if not (0.65 < far < near and 0.09 < near_ratio < 0.85 and far_ratio < near_ratio * 0.75):
            failures.append(f"{key} depth response is not visible")
    for bank in ("night", "midnight"):
        v = results[bank]
        for key in ("steam", "stack"):
            m = v[key]
            # Light smoke in shade can darken the bright half and leave
            # the dark half unchanged. Require coverage, preserve shading,
            # and reject both a black cutout and a self-lit white patch.
            if m["background"] < 12:
                failures.append(f"Missing two-tone control for {key} in {bank}")
            if m["signal"] < 4 or m["residual"] > 0.6 * m["background"]:
                failures.append(f"Missing {key} in {bank}")
            if not 0.55 * m["low"] < m["level"] < m["high"] + 18:
                failures.append(f"{key} is black or overbright in {bank}")
        for key in ("beam", "sprite"):
            if v[key] < 9:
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
