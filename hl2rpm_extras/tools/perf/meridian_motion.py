"""Check Meridian pan traces against the intended camera path and report frame pacing."""
from __future__ import annotations

import argparse
import json
import math
from pathlib import Path

from frames import read_capture, summarize

# Two independent viewpoints per route. Values are the player's origin,
# not the location of the eye. Each camera cut resets the yaw.
VIEWS = {
    "ep2_outland_06": ((-436, 0, 837, 20, 180), (-240, 960, 848, 10, 72)),
    "ep2_outland_07": ((-9851, -9667, 148, 12, 28), (-3055, -12267, 615, -5, 165)),
    "c27_nine": ((68, 880, -40, 2, -45), (438, -137, -39, 6, 170)),
    "c27_station": ((-139, 932, 4, -4, -89), (85, -306, 5, 2, -126)),
    "c27_landing": ((122, 480, 1, 4, -4), (832, 183, 162, 4, 66.4)),
    "c27_pump": ((263, -310, -101, -6, -4), (-351, 230, 3, 6, 146.5)),
}
# Label, view index, yaw speed in degrees per second and scene changes.
SHOTS = (
    ("warm", 0, 0, ""),
    ("entry", 0, 0, ""),
    ("spin", 0, 35, ""),
    ("look", 1, 0, ""),
    ("pan", 1, -26, "cl_weather_tour_spin_speed -26;"),
    ("rain", 1, 0, "sv_weather rain 0;cl_weather_set_wetness 1 1;"),
    ("wetpan", 1, -26, ""),
    ("dusk", 1, 0, "sv_timecycle_set_time 22;"),
    ("stop", 0, 0, "sv_weather clear 0;cl_weather_set_wetness 0 0;"),
)


def route(scene):
    def point(index):
        x, y, z, pitch, yaw = VIEWS[scene][index]
        return f"setpos {x} {y} {z};setang {pitch} {yaw} 0;cl_weather_tour_spin_pitch {pitch};"

    commands = ["|sv_cheats 1;cl_drawhud 0;cl_showfps 0;r_drawviewmodel 0;mat_vsync 0;fps_max 0;"
                "r_hl2rpm_gpuprof 0;noclip;notarget;god;sv_weather_auto 0;sv_timecycle_set_speed 0;"
                "sv_weather partlycloudy 0;sv_timecycle_set_time 13;cl_weather_tour_spin_speed 35;" + point(0)]
    for label, index, speed, change in SHOTS:
        flags = "shot,spin" if speed else "shot"
        commands.append(f"{flags}|{point(index)}{change}echo BENCH_{label}")
    return "\n".join(commands) + "\n"


def angular_error(a, b):
    return (a - b + 180) % 360 - 180


def measure(rows, view, speed, cut):
    """Ignore the first half second only for the pose check, never for performance."""
    pose = [r for r in rows if r["seconds"] >= cut + .5]
    if len(pose) < 2 or pose[-1]["seconds"] - pose[0]["seconds"] < 1:
        raise ValueError("Insufficient motion samples")
    x, y, z, pitch, yaw = view
    largest = max(math.dist((x, y, z), (r["x"], r["y"], r["z"])) for r in pose)
    if largest > 1 or any(abs(angular_error(r["pitch"], pitch)) > .2 for r in pose):
        raise ValueError(f"Camera differs from {view}, max displacement {largest:.2f}")
    # Check the entire arc as well as average velocity. A stalled pan followed
    # by a jump can have the right endpoints and still miss the expensive view.
    deviation = max(abs(angular_error(r["yaw"], yaw + speed*(r["seconds"]-cut))) for r in pose)
    angle = math.fsum(angular_error(r["yaw"], l["yaw"]) for l, r in zip(pose, pose[1:]))
    actual = angle / (pose[-1]["seconds"] - pose[0]["seconds"])
    if abs(actual-speed) > 1 or deviation > (4 if speed else .25):
        raise ValueError(f"Camera speed {actual:.2f} vs {speed}, worst yaw error {deviation:.2f} degrees")
    return round(actual, 3)


def analyze(scene, timeline, rows):
    if [s["label"] for s in timeline] != [step[0] for step in SHOTS]:
        raise ValueError("Expected the complete Meridian motion tour")
    offset = 0
    metrics = {}
    for segment, (label, index, speed, _) in zip(timeline, SHOTS):
        n = segment["frames"]
        samples = rows[offset:offset+n]
        if (not samples or len(samples) != n or samples[0]["frame"] <= segment["cut_frame"]
                or (offset and rows[offset-1]["frame"] > segment["cut_frame"])):
            raise ValueError(f"Trace and tour markers disagree at {label}")
        cut = rows[offset-1]["seconds"] if offset else 0
        try:
            rate = measure(samples, VIEWS[scene][index], speed, cut)
        except ValueError as error:
            raise ValueError(f"{scene} {label} {error}") from error
        offset += n
        if label != "warm":
            metrics[label] = dict(yaw_rate=rate, **summarize(samples))
    if offset != len(rows):
        raise ValueError("Unassigned frames after the final shot")
    metrics["route"] = summarize(rows[timeline[0]["frames"]:])
    return metrics


def check(root):
    info = json.loads((root / "summary.json").read_text(encoding="utf-8"))
    rows = read_capture(root / info["trace_file"])
    return analyze(info["map"], info["timeline"], rows)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--make", choices=VIEWS, help="Write tour commands to stdout")
    parser.add_argument("--details", action="store_true", help="Show every segment")
    parser.add_argument("runs", nargs="*", type=Path, help="Run directories containing summary.json")
    args = parser.parse_args()
    if bool(args.make) == bool(args.runs):
        parser.error("Supply --make or one or more run directories")
    if args.make:
        print(route(args.make), end="")
        return
    for root in args.runs:
        print(root)
        for label, segment in check(root).items():
            if label == "route" or args.details:
                low = segment["slowest_60"]
                slow = f"{low['fps']:.2f}" if low else "n/a"
                print(f"  {label:9} {segment['fps']:7.2f} FPS   p95 {segment['p95_ms']:6.2f} ms   "
                      f"p99 {segment['p99_ms']:6.2f} ms   late {segment['late_pct']:6.2f}%   "
                      f"worst 60 {slow} FPS")


if __name__ == "__main__":
    main()
