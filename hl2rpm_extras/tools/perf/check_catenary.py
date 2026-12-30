"""Check wire coverage in paired r_drawropes on/off shots, not a whole-frame score.

Use the 1080p 960m tours or the 720p chain mask fixture. Only frame-aligned areas with static scenery count.
Motion, changing weather and intermittent artifacts still need visual review.
"""
import argparse
import json
from pathlib import Path
import re

import numpy as np
from PIL import Image

# Labels, FOV, minimum visible samples, max allowed near and fog contrast.
CASES = {
    "c27_square": ("wires", 90, 1500, 80, 39),
    "d1_trainstation_02": ("piazza", 76, 1100, 177, 107),
    "d2_coast_05": ("shore", 90, 1200, 100, 52),
}


def region(name, view):
    if view.shape != (1080, 1920):
        raise ValueError("Expected the original 1080p capture")
    if name == "c27_square":
        return view[200:462, 8:915]
    if name == "d1_trainstation_02":
        # Follow the nearest wire as it crosses the Citadel.
        x = np.arange(650, 1230)
        y = np.rint(86 + .297 * (x - 892)).astype(int)
        return view[y + np.arange(-18, 19)[:, None], x]
    if name == "d2_coast_05":
        return view[235:520, 334:922]
    raise ValueError("Unknown cable route")


def compare(line, background):
    if line.shape != background.shape or not line.size:
        raise ValueError("Reference region mismatch")
    diff = background.astype(np.float32) - line.astype(np.float32)
    return {"visible": int(np.sum(diff > 14)), "bright": int(np.sum(diff < -25)),
            "peak": round(float(np.percentile(diff, 99.8)), 2)}


def links(image):
    # cable/dx8chain has two opaque stripes in one 16-texel repeat.
    # A solid tube and an entirely missing cable both lose this signal.
    if image.shape != (720, 1280):
        raise ValueError("Expected the original 720p cable image")
    parts = {}
    for name, start, end in (("wall", 40, 608), ("sky", 704, 1260)):
        sample = image[341:379, start:end].mean(axis=0)
        # The Forward sky has a strong gradient across the row.
        sample -= np.convolve(np.pad(sample, 5, mode="edge"), np.ones(11)/11, mode="valid")
        lo, hi = np.percentile(sample, [3, 97])
        signed = sample - (lo+hi)*.5
        mask = signed[np.abs(signed) > (hi-lo)*.1] > 0
        parts[name] = {"contrast": round(float(hi-lo), 2),
                       "edges": int((mask[:-1] != mask[1:]).sum())}
    return parts


def read(root):
    root = root.resolve()
    if not (root / "summary.json").is_file():
        reports = list(root.glob("*/summary.json"))
        if len(reports) != 1:
            raise ValueError("Select exactly one run")
        root = reports[0].parent
    info = json.loads((root / "summary.json").read_text(encoding="utf-8"))
    name = info.get("map")
    chain = name == "rpm_lab_cable"
    if not chain and name not in CASES:
        raise ValueError("Unsupported map")
    tour, fov = ("cable_lab", 90) if chain else CASES[name][:2]
    mode = info.get("mode")
    expected = [1280, 720] if chain else [1920, 1080]
    internal = [960, 540] if chain else [1440, 810]
    if mode == "forward" and chain:
        internal = None
    elif mode != "960m":
        raise ValueError("Use 960m or the Forward comparison in the cable fixture")
    cfg = Path(__file__).with_name("meridian_" + tour + ".txt")
    labels = re.findall(r"\becho BENCH_(\w+)", cfg.read_text(encoding="utf-8"))
    paths = [(root / p.replace("\\", "/")).resolve() for p in info["images"]]
    if (info.get("fov_desired") != fov
            or info.get("frame") != internal or info.get("backbuffer") != expected
            or [s["label"] for s in info["steps"]] != labels
            or len(paths) != len(labels) or len(set(paths)) != len(labels)
            or not all(p.is_relative_to(root) and p.is_file() for p in paths)):
        raise ValueError(f"Expected the complete {mode} meridian_{tour} tour at FOV {fov}")
    if chain:
        with Image.open(paths[labels.index("cutout")]) as image:
            return name, links(np.asarray(image.convert("L")))

    def area(i):
        with Image.open(paths[i]) as image:
            return region(name, np.asarray(image.convert("L")))
    return name, {
        labels[0]: compare(area(0), area(labels.index("empty"))),
        "mist": compare(area(labels.index("mist")), area(labels.index("mistempty"))),
    }


def check(name, views):
    if name == "rpm_lab_cable":
        return [f"{key}: missing or distorted chain mask" for key in ("wall", "sky")
                if key not in views or views[key]["contrast"] < 12
                or not 90 <= views[key]["edges"] <= 118]
    _, _, minimum, normal, mist = CASES[name]
    errors = []
    for key, v in views.items():
        if v["visible"] < minimum:
            errors.append(f"{key}: missing or excessively faint wires")
        if v["peak"] > (mist if key == "mist" else normal):
            errors.append(f"{key}: excessive wire contrast")
        if v["bright"] > 160:
            errors.append(f"{key}: bright wires or unmatched backgrounds")
    return errors


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("runs", nargs="+", type=Path)
    failures = []
    for run in parser.parse_args().runs:
        level, values = read(run)
        print(level, json.dumps(values))
        failures.extend(f"{level} {e}" for e in check(level, values))
    if failures:
        raise SystemExit("\n".join(failures))
