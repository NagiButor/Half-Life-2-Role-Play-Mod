"""Temporal contrast in fixed views from meridian_precip_motion.txt.

A screen-space measurement, not a count of live particles. Vehicle,
lightning and camera motion contaminate it. Inspect the videos as well.
"""
import argparse
from collections import deque
from pathlib import Path
import json
import re

import numpy as np
from PIL import Image, ImageFilter


def score(window):
    """Short positive and negative changes relative to both adjacent views."""
    a, sample, b = window
    left = sample.astype(np.int16) - a
    right = sample.astype(np.int16) - b
    # Remove common exposure changes, including the dark adaptation outside.
    for values in (left, right):
        values -= int(np.median(values[::4, ::4]))
    peak = np.minimum(left, right)
    dip = np.maximum(left, right)
    return [float(np.mean(peak >= 6) * 100), float(np.mean(peak >= 15) * 100),
            float(np.mean(dip <= -6) * 100)]


def read(run, name, lag):
    src = run / "hl2rpm"
    buf = deque(maxlen=2 * lag + 1)
    rows = []
    for i in range(9, 145, 2):
        with Image.open(src / f"mdn_{name}{i:04}.tga") as im:
            if im.size not in ((1920, 1080), (1280, 720)):
                raise ValueError("Expected a 720p or 1080p capture")
            w, h = im.size
            # The near half of the street, avoiding the bright sky. The ash
            # shot uses a different wall, the interior shot an enclosed hall.
            crop = (w//30, h//5, w*7//15, h*4//5)
            if name in ("quiet", "ash"):
                crop = (w//5, h//6, w*3//4, h*4//5)
            buf.append(np.asarray(im.crop(crop).convert("L")))
        if len(buf) == buf.maxlen:
            rows.append(score((buf[0], buf[lag], buf[-1])))
    med = np.median(rows, axis=0)
    return dict(frames=len(rows), spacing=lag * 2, bright_pct=round(float(med[0]), 4),
                highlight_pct=round(float(med[1]), 4), dark_pct=round(float(med[2]), 4))


def station_run(run):
    if not (run / "summary.json").is_file():
        (summary,) = run.glob("*/summary.json")
        run = summary.parent
    meta = json.loads((run / "summary.json").read_text(encoding="utf-8"))
    if meta.get("map") != "d1_trainstation_02" or meta.get("fov_desired") != 90:
        raise ValueError("Use the station tour at FOV 90")
    return run, meta


def edge_masks(base):
    if base.ndim != 2 or base.dtype != np.uint8:
        raise ValueError("Need a single 8-bit luma plane")
    # Build the mask before snowfall, so a bright particle cannot become
    # an edge in its own right. A 5x5 footprint tolerates the TAA jitter.
    ref = Image.fromarray(base)
    spread = (np.asarray(ref.filter(ImageFilter.MaxFilter(5)), dtype=np.int16)
              - np.asarray(ref.filter(ImageFilter.MinFilter(5)), dtype=np.int16))
    edge, flat = spread >= 15, spread < 7
    if not edge.any() or not flat.any():
        raise ValueError("The reference needs both edges and flat regions")
    return edge, flat


def bright_mask(base, current):
    if base.shape != current.shape:
        raise ValueError("Need two registered luma crops")
    return (current >= 95) & (current.astype(np.int16) - base >= 27)


def edge_rates(base, current):
    """Bright outliers per 1,000 edge and flat pixels on the night square."""
    edge, flat = edge_masks(base)
    bright = bright_mask(base, current)
    return np.array([1000 * bright[mask].mean() for mask in (edge, flat)])


def transient_age(base, frames):
    """Measure the age of bright pixels, including real slow-moving flakes.

    Only a stationary camera is meaningful. Report the fraction of all
    bright edge samples that have survived for at least four/eight frames.
    """
    edge, flat = edge_masks(base)
    streak = np.zeros_like(base, dtype=np.int32)
    readings = []
    total = age4 = age8 = longest = 0
    for current in frames:
        bright = bright_mask(base, current)
        streak = (streak + 1) * bright
        age = streak[edge]
        hits = int(np.count_nonzero(age))
        total += hits
        age4 += int(np.count_nonzero(age >= 4))
        age8 += int(np.count_nonzero(age >= 8))
        longest = max(longest, int(age.max()))
        readings.append([1000 * hits / len(age), 1000 * bright[flat].mean()])
    if not readings:
        raise ValueError("Need frames of stationary snowfall")
    edge_rate, flat_rate = np.median(readings, axis=0)
    return dict(samples=len(readings), edge_hits=total,
                edge_per_1000=round(float(edge_rate), 3),
                flat_per_1000=round(float(flat_rate), 3), max_age=longest,
                age4_pct=round(age4 * 100 / total, 3) if total else None,
                age8_pct=round(age8 * 100 / total, 3) if total else None)


def read_crops(folder, clip, rect, indices):
    for index in indices:
        path = folder / "hl2rpm" / f"mdn_{clip}{index:04}.tga"
        with Image.open(path) as image:
            if image.size != (1280, 720):
                raise ValueError(f"Unexpected capture dimensions in {path}")
            yield np.asarray(image.crop(rect).convert("L"))


def check_panstop(log):
    ticks = re.findall(r"\[tour-spin\] step=(\d+) sample=(\d+) fps=60 yaw=([-\d.]+)", log)[-4:]
    if len(ticks) == 4:
        steps, samples, yaw = zip(*ticks)
        if (steps[0] == steps[1] and steps[2] == steps[3] and int(steps[2]) == int(steps[1])+1
                and samples == ("0", "120", "0", "120")
                and np.allclose(np.array(yaw, float), [-16, 26, 26, 26], rtol=0, atol=.03)):
            return
    raise ValueError("Expected the continuous 60 Hz yaw sweep and stationary hold")


def measure_panstop(run, reference):
    """Register the turn frame by frame. Count repeated highlights only after the stop."""
    src, meta = station_run(run)
    ref, controls = station_run(reference)
    if src.resolve() == ref.resolve() or meta["mode"] != controls["mode"]:
        raise ValueError("Need a separate reference with a matching AA profile")
    for directory, doc in ((ref, controls), (src, meta)):
        if doc.get("backbuffer") != [1280, 720]:
            raise ValueError("Use the 720p panstop tour")
        check_panstop((directory / "hl2rpm" / "console.log").read_text(encoding="latin-1"))

    # Discard the movie start and final console commands. The reference
    # contains wind and camera jitter, so verify the stop in the image too.
    rect = (734, 14, 1260, 390)
    control = list(read_crops(ref, "panstop", rect, range(2, 239)))
    motion = np.array([np.abs(b.astype(np.int16)-a).mean() for a, b in zip(control, control[1:])])
    if np.median(motion[10:110]) <= 2 or np.median(motion[136:]) >= 1 or motion[118] < 2 or motion[120] > 1:
        raise ValueError("Clean recording is missing the frame 120 stop")
    frames = list(read_crops(src, "panstop", rect, range(2, 239)))
    rates = np.array([edge_rates(a, b) for a, b in zip(control, frames)])
    result = {}
    for name, left, right in (("pan", 6, 114), ("brake", 120, 136), ("hold", 136, 236)):
        edge, flat = np.median(rates[left:right], axis=0)
        result[name] = dict(edge_per_1000=round(float(edge), 3), flat_per_1000=round(float(flat), 3))
    result["stop"] = transient_age(np.median(control[128::8], axis=0).astype(np.uint8), frames[120:])
    return result


def measure_trails(run, reference):
    """Pair the two stationary night views in _snow_motion with a clean run."""
    src, meta = station_run(run)
    ref, controls = station_run(reference)
    crops = {"catch": (784, 23, 1185, 413), "stop": (857, 21, 1270, 403)}
    if src.resolve() == ref.resolve() or meta["mode"] != controls["mode"]:
        raise ValueError("Need a separate reference with a matching AA profile")
    for doc in (meta, controls):
        labels = [s["label"] for s in doc["steps"]]
        if ((doc["width"], doc["height"]) != (1280, 720) or
                any(labels.count(key) != 1 for key in crops)):
            raise ValueError("Use the 720p station snow motion tour")

    result = {}
    for name in crops:
        control = list(read_crops(ref, name, crops[name], range(9, 144, 9)))
        base = np.median(control, axis=0).astype(np.uint8)
        result[name] = transient_age(base, read_crops(src, name, crops[name], range(3, 152)))
    return result


def measure_edges(run):
    """Use after meridian_precip_edges.txt. Keep the negative controls."""
    root, meta = station_run(run)
    names = [s["label"] for s in meta["steps"]]
    paths = dict(zip(names, meta["images"]))
    if len(paths) != len(names) or len(meta["images"]) != len(names):
        raise ValueError("Missing or duplicate captures in edge tour")

    def crop(name):
        with Image.open(root / paths[name]) as image:
            if image.size != (1920, 1080):
                raise ValueError("The tree detail check needs 1920x1080")
            # Include the distant branches, overhead lighting and
            # building on the right of the arch. Exclude the sky light.
            return np.array(image.crop((1176, 35, 1778, 619)).convert("L"))

    bg = crop("skyOff")
    checks = {
        "aa4": ("skyStart", "skyx1", "ice", "still", "return", "draw", "draw2"),
        "aa3": ("native", "native1"),
        "no_lamps": ("nobulb", "unlit"),
        "no_particles": ("skyDry", "nodraw2", "disabled"),
    }
    result = {"mode": meta["mode"]}
    for key, group in checks.items():
        readings = np.stack([edge_rates(bg, crop(name)) for name in group])
        edge, flat = np.median(readings, axis=0)
        result[key] = dict(edge_per_1000=round(float(edge), 2),
                           flat_per_1000=round(float(flat), 2),
                           samples=len(group))
    return result


def measure(run, clips=None):
    run, meta = station_run(run)
    names = {s["label"] for s in meta["steps"]}
    if clips is None:
        clips = ["fine", "rain", "black", "ice", "ash", "quiet"]
        # Older runs have a night pan, but no static snow at this hour.
        # The pan includes moving geometry and cannot replace this sample.
        if "nightice" in names:
            clips.append("nightice")
    if set(clips) - names:
        raise ValueError(f"Missing shots in {run}")
    return {name: read(run, name, 3 if name in ("ash", "ice", "nightice") else 1) for name in clips}


if __name__ == "__main__":
    cli = argparse.ArgumentParser(description=__doc__)
    cli.add_argument("run", type=Path, nargs="+")
    kind = cli.add_mutually_exclusive_group()
    kind.add_argument("--edges", action="store_true", help="Score the night silhouette tour")
    kind.add_argument("--trails", type=Path, metavar="REFERENCE",
                      help="Score consecutive highlights against a matching control tour")
    kind.add_argument("--panstop", type=Path, metavar="REFERENCE",
                      help="Check a moving camera and the 117 frames after its stop")
    args = cli.parse_args()
    for path in args.run:
        print(path)
        if args.panstop:
            value = measure_panstop(path, args.panstop)
        elif args.trails:
            value = measure_trails(path, args.trails)
        else:
            value = measure_edges(path) if args.edges else measure(path)
        print(json.dumps(value, indent=2))
