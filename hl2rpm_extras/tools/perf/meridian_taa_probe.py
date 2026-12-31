#!/usr/bin/env python3
"""Measure the current HDR scene and the resolve in the same render frame.

This is an offline check for the fixed camera and pan in meridian_taa_probe.txt.
It does not record the HUD, the desktop, or a second playthrough.
"""
import argparse
import json
import re
import struct
from pathlib import Path

import numpy as np

from meridian_pose import expand

HEADER = struct.Struct("<10i3f")
LUMA = np.array([.2126, .7152, .0722], dtype=np.float32)
OUTPUT = (1280, 720)
WINDOW = (432, 160, 384, 256)
FRAME_COUNT = 116


def surface(stream, slot, side, index, *, display=OUTPUT, window=WINDOW):
    raw = stream.read(HEADER.size)
    if len(raw) != HEADER.size:
        raise ValueError(f"Missing sample {slot}/{side}/{index}")
    tag, which, i, frame, w, h, x, y, width, height, dx, dy, time = HEADER.unpack(raw)
    if (tag, which, i) != (slot, side, index) or frame < 0:
        raise ValueError("Wrong slot, side or frame order")
    if (w, h) != display and (side or (w, h) != tuple(3*v//4 for v in display)):
        raise ValueError("Unexpected surface resolution")
    expected = tuple(v * w // display[0] for v in window)
    if (x, y, width, height) != expected:
        raise ValueError("Unexpected crop")
    if not np.isfinite([dx, dy, time]).all() or max(abs(dx), abs(dy)) > 1:
        raise ValueError("Bad time or jitter")
    size = width * height * 8
    raw = stream.read(size)
    if len(raw) != size:
        raise ValueError("Incomplete HDR payload")
    color = np.frombuffer(raw, dtype="<f2").reshape(height, width, 4).astype(np.float32)
    if not np.isfinite(color).all():
        raise ValueError("Non-finite scene or depth")
    return (frame, dx, dy, time), (w, h), color


def raster(axis, size, offset, *, display=OUTPUT, window=WINDOW):
    """Match the jittered nearest-tap address in the resolve shader."""
    origin = window[axis]
    centre = (np.arange(window[axis + 2]) + origin + .5) * size / display[axis] - offset
    return np.floor(centre).astype(np.int32) - origin * size // display[axis]


def sample_offset(index):
    """The fixture starts every gesture at Halton sample 1, positive Y down."""
    def radical_inverse(n, base):
        value, weight = 0., 1.
        while n:
            n, digit = divmod(n, base)
            weight /= base
            value += digit * weight
        return value
    phase = index % 16 + 1
    return radical_inverse(phase, 2) - .5, .5 - radical_inverse(phase, 3)


def read_pair(folder, slot, *, check_phase=False, display=OUTPUT, window=WINDOW, count=None):
    count = FRAME_COUNT if count is None else count
    x, y, w, h = window
    if (display not in (OUTPUT, (1920, 1080)) or not 1 <= count <= 150
            or not (0 < w <= 512 and 0 < h <= 320)
            or min(x, y) < 0 or x+w > display[0] or y+h > display[1]
            or any(v % 4 for v in window)):
        raise ValueError("Invalid output crop or sample count")
    view = dict(display=display, window=window)
    scene, output = (folder / f"pair{slot:02d}_{side}.f16" for side in range(2))
    values = np.empty((3, count, h, w), dtype=np.float32)
    resolution, previous = None, None
    with scene.open("rb") as a, output.open("rb") as b:
        for i in range(count):
            src, size, color = surface(a, slot, 0, i, **view)
            dst, _, result = surface(b, slot, 1, i, **view)
            if src != dst or (previous is not None and src[0] != previous + 1):
                raise ValueError("Mismatched frame, jitter or simulation time")
            if check_phase:
                dx, dy = sample_offset(i)
                if max(abs(src[1] - dx), abs(src[2] - dy)) > 2e-6:
                    raise ValueError(f"Unexpected jitter phase in slot {slot}, sample {i}")
            if resolution and size != resolution:
                raise ValueError("Scene size changed during the take")
            previous, resolution = src[0], size
            x = raster(0, size[0], src[1], **view).clip(0, color.shape[1] - 1)
            y = raster(1, size[1], src[2], **view).clip(0, color.shape[0] - 1)
            values[0, i] = (color[..., :3] @ LUMA)[y[:, None], x]
            values[1, i] = result[..., :3] @ LUMA
            values[2, i] = result[..., 3]
        if a.read(1) or b.read(1):
            raise ValueError("More frames than the fixture requested")
    return resolution, values


def recently(mask):
    prior = np.zeros_like(mask)
    for age in range(1, 5):
        prior[age:] |= mask[:-age]
    return prior


def history_z(depth):
    """Decode each tap independently, including mixed moving and static edges."""
    distance = np.abs(np.asarray(depth, dtype=np.float32))
    distance[(depth < 0) & (depth > -2)] *= 32768
    # Airborne sprites have no previous opaque surface at this tap.
    # Keep the shader's invalid-neighbour distance out of the actor band.
    distance[depth == -2.25] = 1e6
    return distance


def rain_route(route):
    """Change the weather in the same four gesture takes."""
    setup = "sv_weather partlycloudy 0;"
    if route.count(setup) != 1:
        raise ValueError("Expected one weather preset in the gesture fixture")
    return route.replace(setup, "sv_weather rain 0;cl_weather_precip_slant -0.04 -0.2;"
                         "r_weather_rain 1;r_precip_cull_debug 1;cl_weather_set_wetness 0.85 0.52;")


def rain_population(log, slot):
    start = log.partition(f"BENCH_pair{slot}")[2]
    block, end, _ = start.partition(f"[taa-pair] submitted {FRAME_COUNT} frames for slot {slot}")
    hits = [int(x) for x in re.findall(r"layer=hl2rpm_rain [^\r\n]*?active=(\d+)", block)]
    if not end or not hits or min(hits) == 0:
        raise RuntimeError(f"Missing live rain during gesture {slot}")
    return dict(samples=len(hits), minimum=min(hits), maximum=max(hits))


def bands(current, depth, *, rain=False):
    distance = history_z(depth)
    near = (distance > 60) & (distance < 192)
    # In the rain capture the median sky is ~.26 in linear light.
    # The sleeve's 90th percentile is ~.025. Keep a gap between
    # the bands and use the same limits for both shader revisions.
    actor = near & (current < (.035 if rain else .16))
    bright = current > (.12 if rain else .34)
    valid = np.zeros_like(bright)
    valid[12:105, 10:188, 19:-19] = True
    uncovered = bright & recently(actor) & valid
    incoming = recently(bright) & valid
    # The history alpha stores dilated foreground depth. A bright tap
    # whose depth was borrowed is at the rim and can legitimately blend.
    return {
        "exposed": uncovered & ~near & ~expand(~bright, 1),
        "incoming": incoming & ~expand(~actor, 2),
        "bright_rim": uncovered & near,
        "dark_rim": incoming & actor & expand(~actor, 2),
    }


def measure(current, result, depth, *, rain=False):
    if current.shape != result.shape or current.shape != depth.shape or current.ndim != 3:
        raise ValueError("Mismatched capture dimensions")
    return masked_scores(current, result, bands(current, depth, rain=rain))


def masked_scores(current, result, masks):
    report = {}
    for name, mask in masks.items():
        count = int(mask.sum())
        if count < 1000:
            raise ValueError(f"Not enough {name} samples for a moving foreground")
        # A small toe avoids unbounded ratios near black. Count residuals
        # in the direction of the preceding surface, not every AA change.
        a, b = current[mask], result[mask]
        if min(a.min(), b.min()) < 0 or not (np.isfinite(a).all() and np.isfinite(b).all()):
            raise ValueError("Invalid radiance")
        ratio = np.log2((a + .015) / (b + .015))
        if name in ("incoming", "dark_rim"):
            ratio = -ratio
        severe = int(np.count_nonzero(ratio > 1.))
        report[name] = dict(samples=count, over_one_stop=severe,
                            percent=round(100 * severe / count, 4),
                            absolute_stops=round(float(np.abs(ratio).mean()), 4))
    return report


def compare_registered(before, after, *, rain=False):
    """Choose comparable foreground and background samples in each of two passes.

    PCF particles need not follow identical trajectories. Keep the pixels
    classified into the same band, and report how much was discarded.
    """
    if any(a.shape != before[0].shape or a.ndim != 3 for a in (*before, *after)):
        raise ValueError("Mismatched capture dimensions")
    old = bands(before[0], before[2], rain=rain)
    new = bands(after[0], after[2], rain=rain)
    common = {name: mask & new[name] for name, mask in old.items()}
    first = masked_scores(*before[:2], common)
    second = masked_scores(*after[:2], common)
    return {key: dict(union=int((old[key] | new[key]).sum()),
                      before=first[key], after=second[key]) for key in common}


def matched_pair(reference, run, slot, rain):
    if reference.resolve() == run.resolve():
        raise ValueError("Need two distinct recordings")
    a, before = read_pair(reference / "logs/meridian", slot, check_phase=True)
    b, after = read_pair(run / "logs/meridian", slot, check_phase=True)
    if a != b:
        raise ValueError("Cannot compare different render scales")
    if rain:
        for root in (reference, run):
            rain_population((root / "console.log").read_text(encoding="latin-1"), slot)
    return dict(reference=str(reference), run=str(run), slot=slot, resolution=a,
                frames=FRAME_COUNT, **compare_registered(before, after, rain=rain))


def assess_run(root, log, mode, *, rain=False):
    poses = [row for row in log.splitlines() if row.startswith("Pose probe cheer1 index ")]
    if len(poses) != 4 or len(set(poses)) != 1:
        raise RuntimeError("Expected four matching arm sequences")
    reports = {}
    names = ("joints_fixed", "joints_pan", "root_fixed", "root_pan")
    for slot, label in enumerate(names, 1):
        if log.count(f"[taa-pair] submitted {FRAME_COUNT} frames for slot {slot}\n") != 1:
            raise RuntimeError(f"Missing or repeated TAA probe {slot}")
        size, values = read_pair(root / "logs/meridian", slot, check_phase=True)
        if size != (OUTPUT if mode == "native" else (960, 540)):
            raise RuntimeError("Unexpected TAA input size")
        reports[label] = dict(resolution=size, frames=FRAME_COUNT, halton_start=1,
                              **measure(*values, rain=rain))
        if rain:
            reports[label]["live_rain"] = rain_population(log, slot)
        del values
    return reports


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("run", type=Path, nargs="+", help="Fresh isolated hl2rpm game folder")
    parser.add_argument("--slots", type=int, nargs="+", choices=range(1, 5), default=[1, 2, 3, 4])
    parser.add_argument("--rain", action="store_true", help="Read a --probe-rain take")
    parser.add_argument("--reference", type=Path, help="Compare against a recording with the same phase")
    args = parser.parse_args()
    for root in args.run:
        for slot in args.slots:
            if args.reference:
                print(json.dumps(matched_pair(args.reference, root, slot, args.rain)))
                continue
            size, values = read_pair(root / "logs/meridian", slot)
            print(json.dumps(dict(run=str(root), slot=slot, resolution=size,
                                  frames=FRAME_COUNT, **measure(*values, rain=args.rain))))
            del values


if __name__ == "__main__":
    main()
