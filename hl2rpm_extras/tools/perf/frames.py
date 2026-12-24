"""Analyze rpm_record_frames CSV data without external packages."""
from __future__ import annotations

import argparse
import csv
import json
import math
import statistics
from pathlib import Path

FIELDS = "frame seconds frame_ms x y z pitch yaw roll".split()


VIEW_FIELDS = FIELDS + ["before_view_ms", "view_ms"]
GPU_FIELDS = VIEW_FIELDS + ["gpu_ms", "gpu_period_ms"]
QUEUE_FIELDS = GPU_FIELDS + ["gpu_sequence", "queue_ms", "worker_ms"]


def read_capture(path: Path) -> list[dict]:
    with path.open(newline="", encoding="utf-8-sig") as f:
        reader = csv.DictReader(f)
        if reader.fieldnames not in (FIELDS, VIEW_FIELDS, GPU_FIELDS, QUEUE_FIELDS):
            raise ValueError(f"{path} is not an rpm_record_frames CSV")
        rows = []
        previous = 0
        for line, row in enumerate(reader, 2):
            try:
                sample = {k: float(row[k]) for k in reader.fieldnames}
                sample["frame"] = int(row["frame"])
            except (TypeError, ValueError) as e:
                raise ValueError(f"{path}:{line} malformed frame") from e
            if (None in row or not all(math.isfinite(v) for v in sample.values())
                    or sample["seconds"] <= previous or sample["frame_ms"] <= 0
                    or (rows and sample["frame"] <= rows[-1]["frame"])):
                raise ValueError(f"{path}:{line} invalid frame or timestamp")
            if abs((sample["seconds"] - previous) * 1000 - sample["frame_ms"]) > .06:
                raise ValueError(f"{path}:{line} possible gap in timeline")
            if "view_ms" in sample:
                residual = sample["frame_ms"] - sample["before_view_ms"] - sample["view_ms"]
                if min(sample["view_ms"], sample["before_view_ms"]) < 0 or residual < -.001:
                    raise ValueError(f"{path}:{line} invalid view timings")
                sample["after_view_ms"] = round(max(0., residual), 5)
            if "gpu_ms" in sample:
                render, period = sample["gpu_ms"], sample["gpu_period_ms"]
                if min(render, period) < 0 or (period and (render == 0 or render > period + .001)):
                    raise ValueError(f"{path}:{line} invalid GPU timestamps")
            if "gpu_sequence" in sample:
                seq = int(row["gpu_sequence"])
                sample["gpu_sequence"] = seq
                if (min(seq, sample["queue_ms"], sample["worker_ms"]) < 0
                        or (not seq and (render or sample["worker_ms"] or sample["queue_ms"]))
                        or (period and (not rows or rows[-1]["gpu_sequence"] + 1 != seq))):
                    raise ValueError(f"{path}:{line} invalid material queue timestamps")
            rows.append(sample)
            previous = sample["seconds"]
    if not rows:
        raise ValueError(f"{path} contains no frames")
    return rows


def slowest_window(rows: list[dict], key: str, count=60):
    """Worst contiguous window. Never bridge an unavailable GPU interval."""
    begin = 0
    elapsed = maximum = 0.
    peak = None
    for i, row in enumerate(rows):
        ms = row[key]
        if not ms:
            begin = i + 1
            elapsed = 0.
            continue
        elapsed += ms
        if i - begin >= count:
            elapsed -= rows[begin][key]
            begin += 1
        if i - begin + 1 == count and elapsed > maximum:
            maximum = elapsed
            peak = dict(first_frame=rows[begin]["frame"], last_frame=row["frame"],
                        fps=round(count * 1000 / elapsed, 2), ms=round(elapsed, 3))
    return peak


def gpu_cadence(rows: list[dict], target):
    """Periods between adjacent GPU end timestamps. Zero is unavailable."""
    periods = sorted(row["gpu_period_ms"] for row in rows if row.get("gpu_period_ms", 0) > 0)
    n = len(periods)
    if not n:
        return None
    worst = max(rows, key=lambda row: row["gpu_period_ms"])
    over = sum(p > 1000 / target for p in periods)
    return dict(periods=n, coverage_pct=round(100*n/len(rows), 2),
                fps=round(1000*n/math.fsum(periods), 2),
                mean_view_ms=round(statistics.mean(r["gpu_ms"] for r in rows if r["gpu_period_ms"]), 3),
                p95_ms=round(periods[(95*n-1)//100], 3), p99_ms=round(periods[(99*n-1)//100], 3),
                late_pct=round(100*over/n, 3), late_periods=over,
                slowest_60=slowest_window(rows, "gpu_period_ms"),
                worst_frame=worst["frame"], worst_ms=worst["gpu_period_ms"])


def summarize(rows: list[dict], target=60) -> dict:
    """Nearest-rank percentiles match the console. Timing is wall clock."""
    if not rows or not (0 < target <= 10000):
        raise ValueError("Need frames and a positive target FPS")
    n = len(rows)
    budget = 1000 / target
    ordered = sorted(s["frame_ms"] for s in rows)
    total = math.fsum(ordered)
    over = [dt for dt in ordered if dt > budget]
    worst = max(rows, key=lambda r: r["frame_ms"])
    run = peak = 0
    for row in rows:
        run = run + 1 if row["frame_ms"] > budget else 0
        peak = max(peak, run)
    slow = ordered[-math.ceil(n / 100):]
    return dict(frames=n, seconds=round(total / 1000, 6), fps=round(n * 1000 / total, 2),
                **{f"p{p}_ms": round(ordered[(p * n - 1) // 100], 3) for p in (50, 95, 99)},
                slowest_percent_fps=round(1000 / statistics.mean(slow), 2),
                target_fps=target, late_frames=len(over), late_pct=round(len(over) * 100 / n, 3),
                longest_late_run=peak, worst=worst, slowest_60=slowest_window(rows, "frame_ms"),
                gpu=gpu_cadence(rows, target) if "gpu_ms" in rows[0] else None)


def main():
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument("capture", nargs="+", type=Path)
    ap.add_argument("--target", default=60, type=float)
    ap.add_argument("--json", action="store_true")
    opts = ap.parse_args()
    results = []
    for path in opts.capture:
        stats = summarize(read_capture(path), opts.target)
        results.append({"source": str(path), **stats})
        if not opts.json:
            w = stats["worst"]
            print(f"{path.name}  {stats['frames']} frames, {stats['seconds']:.2f} s, "
                  f"{stats['fps']:.2f} FPS, slowest 1% {stats['slowest_percent_fps']:.2f} FPS\n"
                  f"  p95 {stats['p95_ms']:.2f} ms, p99 {stats['p99_ms']:.2f} ms, "
                  f"{stats['late_pct']:.2f}% over budget, longest run {stats['longest_late_run']}\n"
                  f"  worst {w['frame_ms']:.2f} ms at {w['seconds']:.3f} s. "
                  f"setpos {w['x']} {w['y']} {w['z']}; setang {w['pitch']} {w['yaw']} {w['roll']}")
            if stats["slowest_60"]:
                print(f"  slowest 60 consecutive updates {stats['slowest_60']['fps']:.2f} FPS")
            if gpu := stats["gpu"]:
                print(f"  GPU intervals {gpu['periods']} ({gpu['coverage_pct']:.2f}% of rows), "
                      f"{gpu['fps']:.2f} FPS, p95 {gpu['p95_ms']:.2f} ms, "
                      f"p99 {gpu['p99_ms']:.2f} ms, {gpu['late_pct']:.2f}% over budget")
    if opts.json:
        print(json.dumps(results, indent=2))


if __name__ == "__main__":
    main()
