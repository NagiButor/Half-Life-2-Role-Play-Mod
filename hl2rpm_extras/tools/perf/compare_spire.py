"""Measure d1_trainstation_02 air regressions in two meridian_spire image tours.

Use the same map, settings and resolution for both builds. Scores locate
failure modes, they do not certify every prop or replace the moving views.
"""
import argparse
import json
import re
from pathlib import Path

import numpy as np
from PIL import Image

TOUR = Path(__file__).with_name("meridian_spire.txt")
LABELS = re.findall(r"\becho BENCH_(\w+)", TOUR.read_text(encoding="utf-8"))
# In 1600 x 900 screen space at horizontal FOV 76. Stay off the
# silhouette, sky and intentional vertical alpha fade.
BOXES = {
    "strut": (746, 451, 756, 475),
    "upper": (794, 368, 820, 392),
    "lower": (789, 543, 811, 567),
    "glint": (772, 338, 780, 362),
    "sky": (679, 405, 705, 429),
}


def read_run(root):
    root = root.resolve()
    if not (root / "summary.json").exists():
        files = list(root.glob("*/summary.json"))
        if len(files) != 1:
            raise ValueError(f"Expected a single run under {root}")
        root = files[0].parent
    data = json.loads((root / "summary.json").read_text(encoding="utf-8"))
    w, h = data["width"], data["height"]
    if (data["map"] != "d1_trainstation_02" or data["fov_desired"] != 76
            or data["mode"] not in ("960m", "native") or w * 9 != h * 16 or h < 720
            or data.get("backbuffer") != [w, h] or not data.get("frame")
            or [row["label"] for row in data["steps"]] != LABELS
            or len(set(data.get("images", []))) != len(LABELS) or len(data["images"]) != len(LABELS)):
        raise ValueError(f"Expected a 16:9 meridian_spire image tour at FOV 76 in {root}")
    planes = {}
    for label, image in zip(LABELS, data["images"]):
        path = (root / image.replace("\\", "/")).resolve()
        if not path.is_relative_to(root):
            raise ValueError(f"Bad capture path for {label}")
        with Image.open(path) as src:
            if src.size != (w, h):
                raise ValueError(f"Unexpected screenshot size for {label}")
            view = src.convert("L").resize((1600, 900), Image.Resampling.BILINEAR)
        planes[label] = np.asarray(view, dtype=np.float32)
        if planes[label].std() < 3.0:
            raise ValueError(f"Flat capture at {label}")
    return data, planes


def sample(view, box):
    left, top, right, bottom = box
    return float(view[top:bottom, left:right].mean())


def measure(planes):
    def contrast(label, region, reference):
        return abs(sample(planes[label], BOXES[region]) - sample(planes[label], BOXES[reference]))

    def error(left, right):
        return float(np.abs(planes[left] - planes[right]).mean())

    return {
        "rain_upper_lower": contrast("rain", "upper", "lower"),
        "rain_strut_lower": contrast("rain", "strut", "lower"),
        "mist_upper_lower": contrast("mist", "upper", "lower"),
        "mist_strut_lower": contrast("mist", "strut", "lower"),
        "day_glint_above_body": contrast("key", "glint", "lower"),
        "day_body_sky": contrast("key", "lower", "sky"),
        "mist_fused_mae": error("mist", "fused"),
        "clear_return_mae": error("key", "return"),
        "indoor_air_mae": error("inside", "insidebare"),
        "porch_air_mae": error("facade", "noair"),
    }


def compare(before, after):
    runs = [read_run(root) for root in (before, after)]
    for key in ("width", "height", "mode", "frame"):
        if runs[0][0][key] != runs[1][0][key]:
            raise ValueError(f"Mixed settings for {key}")
    result = {}
    for name, (data, planes) in zip(("before", "after"), runs):
        steps = data["steps"]
        total = sum(row["frames"] for row in steps)
        result[name] = {
            "image": {k: round(v, 2) for k, v in measure(planes).items()},
            "frames": total,
            "fps": round(total / sum(row["seconds"] for row in steps), 2),
            "slowest_view_fps": min(row["fps"] for row in steps),
            "late_pct": round(100 * sum(row["over60"] for row in steps) / total, 2),
        }
    return result


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("before", type=Path)
    parser.add_argument("after", type=Path)
    args = parser.parse_args()
    print(json.dumps(compare(args.before, args.after), indent=2))


if __name__ == "__main__":
    main()
