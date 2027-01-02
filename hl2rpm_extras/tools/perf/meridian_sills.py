"""Compare two in-game Meridian captures of the station or telephone court.

Pass game directories containing console.log and a clean screenshots folder.
Use the corresponding meridian_sills_*.txt with the 960m profile at 1920x1080.
The two runs must use the same BSP. Debug views are proof of the material
and lighting paths, and are deliberately excluded from timing comparisons.
"""
from __future__ import annotations

import argparse
import hashlib
import json
from pathlib import Path
import re

import numpy as np
from PIL import Image


LIGHT = ("clear", "day", "wet", "fog", "night", "return")
WEATHER = ("clear", "clear", "rain", "fog", "clear", "clear")
STEPS = [light+side for light in LIGHT for side in "AB"] + ["view1", "view2", "view0"]
VIEWS = {
    "station": ((0, -1069, 66, 6, -90), (0, -831, 66, 0, -90)),
    "square": ((-2074, 633, 24, -10, 108), (-2118, 729, 24, 12, 45)),
}


def validate_views(log, scene, labels):
    # setpos reaches the server after the commands on its line. getpos on
    # the next step reports the view used for the preceding JPEG. Source
    # can print the angle before the position and omit the trailing LF.
    cuts = re.split(r"\[tour-cut\] step=(\d+) frame=\d+", log)
    sections = dict(zip(map(int, cuts[1::2]), cuts[2::2]))
    for key, tag in labels.items():
        step = int(key)
        # view0 only resets debug shading and holds the view2 camera.
        section = sections.get(step if tag == "view0" else step+1, "")
        pos = re.search(r"(?m)^setpos ([\d.-]+) ([\d.-]+) ([\d.-]+);", section)
        angles = re.search(r"(?m)(?:^|;)setang ([\d.-]+) ([\d.-]+) [\d.-]+", section)
        if not pos or not angles:
            raise ValueError(f"Missing camera proof at {tag}")
        actual = [float(v) for v in pos.groups()+angles.groups()]
        expected = VIEWS[scene][int(tag.endswith("B"))]
        if not np.allclose(actual, expected, rtol=0, atol=.15):
            raise ValueError(f"Camera mismatch at {tag}: {actual}")


def trace(log, scene):
    markers = re.findall(r"(?m)(?:^|;)SILL_(\w+)", log)
    if markers != STEPS:
        raise ValueError(f"Wrong sequence on {scene}: {markers}")
    active = re.findall(r"(?m)^Weather (\w+) \(blend 1\.00, active 1", log)
    if tuple(active[-len(LIGHT):]) != WEATHER:
        raise ValueError("Weather failed to settle")
    for cv, value in (("r_deferred", "1"), ("r_deferred_aa", "4"),
                      ("r_deferred_taau", "1"), ("r_hl2rpm_renderscale", "0.75")):
        if f'"{cv}" = "{value}"' not in log:
            raise ValueError(f"Expected 960m settings including {cv} {value}")
    if scene == "station":
        if "[pbr] glass/glasswindow008d | DEFERRED_GLASS" not in log:
            raise ValueError("Missing translucent sidelight")
    elif not re.search(r"\[skyvis\] .*complete=1", log):
        raise ValueError("Missing sky visibility atlas")
    # The threaded console may flush [tour-times] before [tour].
    labels = dict(re.findall(r"\[tour\] step (\d+) .*echo SILL_(\w+)", log))
    rows = re.findall(r"\[tour-times\] step=(\d+) .*p50_ms=([\d.]+) p95_ms=([\d.]+)", log)
    times = {key: [float(a), float(b)] for key, a, b in rows}
    if list(labels.values()) != STEPS or not labels.keys() <= times.keys():
        raise ValueError("Incomplete frame statistics")
    validate_views(log, scene, labels)
    return {tag: times[key] for key, tag in labels.items()}


def measurements(rgb, scene):
    # Signal levels in the presented 8-bit image, not physical luminance.
    y = rgb @ np.array([.25,.5,.25], dtype=np.float32)
    if scene == "station":
        sample = y[405:635,214:325]
        control = y[283:403,575:818]  # solid door leaf
    else:
        # Follow the middle of the course under the barred window.
        x = np.arange(1400,1880)
        centre = np.int32(932+(x-1400)*.094)
        sample = y[centre[None,:]+np.arange(-9,10)[:,None],x]
        control = y[363:484,737:947]
    return dict(mean=round(float(sample.mean()),2),
                spread=round(float(np.ptp(np.percentile(sample,[5,95]))),2),
                control=round(float(control.mean()),2))


def capture(directory, scene):
    times = trace((directory/"console.log").read_text("utf8", errors="replace"), scene)
    images = sorted((directory/"screenshots").glob(f"c27_{scene}[0-9][0-9][0-9][0-9].jpg"))
    if len(images) != len(STEPS):
        raise ValueError("Expected one clean set of 15 JPEGs")
    out = {}
    for tag, path in zip(STEPS, images):
        with Image.open(path) as im:
            if im.size != (1920,1080):
                raise ValueError(f"Unexpected viewport {im.size}")
            out[tag] = measurements(np.asarray(im.convert("RGB"),dtype=np.float32),scene)
        if not tag.startswith("view"):
            out[tag]["p50_ms"], out[tag]["p95_ms"] = times[tag]
    return out


def compare(scene, before, after):
    issues = []
    for label, a in before.items():
        if label.startswith("view"):
            continue
        b = after[label]
        if abs(b["control"]-a["control"]) > 12:
            issues.append(f"Review exposure or pose at {label}")
        if label in ("clearA", "wetA", "returnA"):
            if scene == "station":
                if b["spread"] < 45 or b["spread"] < a["spread"]+25:
                    issues.append(f"Lost the exterior behind the sidelight at {label}")
            elif a["mean"]-b["mean"] < 16 or b["mean"] <= 12 or b["spread"] < 12:
                issues.append(f"Check exposed course below the grille at {label}")
    if abs(after["view0"]["mean"]-after["returnA"]["mean"]) > 9:
        issues.append("Normal lighting did not return after debugging")
    return issues


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("scene", choices=VIEWS)
    parser.add_argument("before", type=Path)
    parser.add_argument("after", type=Path)
    parser.add_argument("--bsp", type=Path, help="Mounted base BSP for captures with no loose map")
    args = parser.parse_args()
    shots = [args.before, args.after]
    files = [d/"maps"/f"c27_{args.scene}.bsp" for d in shots]
    if args.bsp:
        files = [f if f.is_file() else args.bsp for f in files]
    if not all(f.is_file() for f in files):
        parser.error("Include each tested BSP or supply --bsp for the shared mount")
    digests = {hashlib.sha256(f.read_bytes()).hexdigest() for f in files}
    if len(digests) != 1:
        parser.error("Different maps cannot isolate a shader change")
    old, new = (capture(d,args.scene) for d in shots)
    issues = compare(args.scene, old, new)
    print(json.dumps(dict(bsp=digests.pop(),before=old,after=new,review=issues),indent=2))
    return int(bool(issues))


if __name__ == "__main__":
    raise SystemExit(main())
