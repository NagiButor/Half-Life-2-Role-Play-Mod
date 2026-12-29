"""Validate Meridian's West Station walk using the actual frame trace.

Use meridian_c27_station.txt with --seconds 7 --frames --timing-only and
--story. Pass the result directory containing summary.json. Cuts and slow
frames count even while player movement is ramping up.
"""
from __future__ import annotations

import argparse
import json
from pathlib import Path

from frames import read_capture, summarize
from meridian_motion import angular_error, measure


VIEWS = {
    "glass": (309, -1061, 1, -12, -93),
    "latch": (12, -1059, 1, -21, -90),
    "piers": (-57, -921, 1, -9, 1),
    "service": (424, -842, 1, -2, 0),
    # Spawn at +5, then settle on the threshold before comparing poses.
    "screen": (1, -284, 2.56, -8, -90),
}
ORDER = (*VIEWS, "cross")


def cross(rows, cut):
    samples = [r for r in rows if r["seconds"] >= cut+.5]
    if len(samples) < 2:
        raise ValueError("Short strafe")
    if any(abs(s["y"]+1052) > 1 or abs(s["z"]) > 1 or abs(s["pitch"]+6) > .25
           or abs(angular_error(s["yaw"], -90)) > .25 for s in samples):
        raise ValueError("Left the path between the two windows")
    residual = [s["x"]+355-86*(s["seconds"]-cut) for s in samples]
    if max(map(abs, residual)) > 16 or max(residual)-min(residual) > 8:
        raise ValueError(f"Strafe drift or obstruction ({min(residual):.2f}..{max(residual):.2f} HU)")
    return round(samples[-1]["x"]-samples[0]["x"], 2)


def analyze(segments, rows):
    expected = [item for i, name in enumerate(ORDER) for item in (name, f"setup{3+2*i}")]
    if [s["label"] for s in segments] != expected:
        raise ValueError("Unexpected West Station route")
    offset, covered, metrics = 0, [], {}
    for s in segments:
        name, n = s["label"], s["frames"]
        batch = rows[offset:offset+n]
        cut = rows[offset-1]["seconds"] if offset else 0
        if (len(batch) != n or not batch or batch[0]["frame"] <= s["cut_frame"]
                or offset and rows[offset-1]["frame"] > s["cut_frame"]):
            raise ValueError(f"Bad cut at {name}")
        offset += n
        if name not in ORDER:
            continue
        if not 7 <= batch[-1]["seconds"]-cut < 8:
            raise ValueError(f"{name} needs --seconds 7. Check for long stalls")
        if name == "cross":
            distance = cross(batch, cut)
        else:
            measure(batch, VIEWS[name], 0, cut)
        metrics[name] = summarize(batch)
        covered.extend(batch)
    if offset != len(rows):
        raise ValueError("Unaccounted frames")
    return {"segments": metrics, "distance_after_start": distance, "total": summarize(covered)}


def verify(root):
    info = json.loads((root / "summary.json").read_text(encoding="utf-8"))
    if info["map"] != "c27_station":
        raise ValueError("Expected c27_station")
    log = (root / "hl2rpm" / "console.log").read_text(encoding="utf-8", errors="replace")
    if "setpos into world" in log.lower():
        raise ValueError("Player hull intersects solid geometry")
    return analyze(info["timeline"], read_capture(root / info["trace_file"]))


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("captures", nargs="+", type=Path)
    for root in parser.parse_args().captures:
        report = verify(root)
        print(root.name, "cross", report["distance_after_start"], "HU after first half second")
        for key, v in {**report["segments"], "total": report["total"]}.items():
            print(f"{key:9} {v['fps']:7.2f} fps   p95 {v['p95_ms']:6.2f} ms   "
                  f"p99 {v['p99_ms']:6.2f} ms   late {v['late_pct']:6.2f}%")
