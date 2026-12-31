"""Checkpoint cubemap checks for meridian_material_masks.txt.

The upper right wall panel is metalcombine001. The companion tour
meridian_material_stride.txt crosses other env_cubemap volumes on the
way out of the checkpoint. Inspect those images in motion as well. These tests
characterize one view of one material on d1_trainstation_02.
"""
import argparse
import json
from pathlib import Path

import numpy as np
from PIL import Image


def panel(data, name):
    if data.ndim != 3 or data.shape[2] != 3:
        raise ValueError(f"{name}: expected RGB")
    h, w = data.shape[:2]
    if (w, h) not in ((1920, 1080), (1280, 720)):
        raise ValueError(f"{name}: use the 16:9 tour at 1080p or 720p")
    return data[:round(h * .25), round(w * .766):round(w * .963)].astype(np.float32)


def measure(patches):
    """Compare modes to negative controls and the return to the day preset."""
    luma = {k: rgb @ np.array([.299, .587, .114], dtype=np.float32)
            for k, rgb in patches.items()}
    q90 = {k: float(np.percentile(value, 90)) for k, value in luma.items()}
    # The green marker denotes successful box projection. The unprojected
    # direction is blue. Brightness alone cannot identify the branch.
    red, green, blue = patches["postbounds"].transpose(2, 0, 1)
    hit = float(np.mean((green > red + 40) & (green > blue + 40)))
    projected = luma["postreal"]
    flat = float(abs(projected - luma["postflat"]).mean())
    repeat = float(abs(projected - luma["restore"]).mean())
    light = q90["postreal"] - q90["postoff"]
    night = q90["shiftNight"] - q90["nightOff"]
    checks = {
        "visible_mask": q90["postmask"] > 100,
        "bounds_cover_panel": hit > .8,
        "daylight_highlight": light > 30,
        "night_attenuation": 0 <= night < .5 * light,
        "box_changes_direction": flat > 2 + 2 * repeat,
        "daylight_returns": abs(q90["restore"] - q90["postreal"]) < 20,
    }
    return dict(checks=checks, p90={k: round(v, 2) for k, v in q90.items()},
                pcc_coverage=round(hit, 3), pcc_delta=round(flat, 2),
                repeat_delta=round(repeat, 2))


def assess(run):
    if not (run / "summary.json").exists():
        (summary,) = run.glob("*/summary.json")
        run = summary.parent
    doc = json.loads((run / "summary.json").read_text(encoding="utf-8"))
    if doc["map"] != "d1_trainstation_02" or doc["fov_desired"] != 90:
        raise ValueError("Use the station checkpoint at FOV 90")
    names = [s["label"] for s in doc["steps"]]
    if len(names) != len(doc["images"]) or len(names) != len(set(names)):
        raise ValueError("Missing or duplicate captures")
    paths = dict(zip(names, doc["images"]))
    patches = {}
    for label in ("postreal", "postoff", "postmask", "postbounds", "postflat",
                  "shiftNight", "nightOff", "restore"):
        with Image.open(run / paths[label]) as image:
            if image.size != (doc["width"], doc["height"]):
                raise ValueError(f"Size mismatch in {label}")
            patches[label] = panel(np.asarray(image.convert("RGB")), label)
    return measure(patches)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("run", type=Path, nargs="+")
    failed = False
    for folder in parser.parse_args().run:
        score = assess(folder)
        print(folder, json.dumps(score, indent=2))
        failed |= not all(score["checks"].values())
    raise SystemExit(int(failed))
