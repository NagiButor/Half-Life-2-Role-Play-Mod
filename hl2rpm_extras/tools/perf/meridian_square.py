"""Validate the West Station Square comparison including the walk past the booth."""
from pathlib import Path
import argparse
import json

from frames import read_capture, summarize
from meridian_motion import measure, angular_error


VIEWS = {
    "depot": ((-1036, -1423, -41, -4, 157), 0),
    "car": ((-1318, -1219, 1, 0, 62), 18),
    "crossing": ((97, -1136, -47, -5, 105), -22),
    "gate": ((1403, -1223, -46, -12, -2), 0),
    "bridge": ((1127, 151, 229, 16, -173), 16),
}
ORDER = ("shelter", *VIEWS)


def sidewalk(rows, cut):
    # In an 8 second step a strafe with cl_sidespeed 89 passes both of
    # the shelter screens and the waiting bench. The next cut is .5 s later.
    samples = [r for r in rows if r["seconds"] >= cut+.5]
    if len(samples) < 2 or samples[-1]["seconds"]-cut < 8:
        raise ValueError("Short walk")
    if any(abs(s["x"]-132) > 1 or abs(s["z"]+42) > 1 or abs(s["pitch"]) > .25
           or abs(angular_error(s["yaw"], 0)) > .25 for s in samples):
        raise ValueError("Left the walkway or turned away from the ticket office")
    residual = [p["y"]+36+89*(p["seconds"]-cut) for p in samples]
    if max(map(abs, residual)) > 16 or max(residual)-min(residual) > 8:
        raise ValueError(f"Check strafe speed over the whole route, residuals {min(residual):.2f} to {max(residual):.2f}")
    return round(samples[0]["y"]-samples[-1]["y"], 2)


def verify(root):
    info = json.loads((root / "summary.json").read_text(encoding="utf-8"))
    if info["map"] != "c27_square":
        raise ValueError("Expected c27_square")
    log = (root / "hl2rpm" / "console.log").read_text(encoding="utf-8", errors="replace")
    if "setpos into world" in log.lower():
        raise ValueError("Player hull intersects solid geometry")
    rows = read_capture(root / info["trace_file"])
    return analyze(info["timeline"], rows)


def analyze(segments, rows):
    paired = [f"{k}0" for k in ORDER] + [f"{k}1" for k in reversed(ORDER)]
    expected = ["idle", paired[0], "setup3", *paired[1:-1], "setup14", paired[-1], "setup16"]
    if [s["label"] for s in segments] != expected:
        raise ValueError("Unexpected comparison route")
    offset, covered, poses, metrics = 0, [], {}, {}
    for s in segments:
        name = s["label"]
        n = s["frames"]
        batch = rows[offset:offset+n]
        cut = rows[offset-1]["seconds"] if offset else 0
        if (len(batch) != n or not batch or batch[0]["frame"] <= s["cut_frame"]
                or (offset and rows[offset-1]["frame"] > s["cut_frame"])):
            raise ValueError(f"Timing cut mismatch at {name}")
        offset += n
        if name not in paired:
            continue
        kind = name[:-1]
        try:
            if not 8 <= batch[-1]["seconds"]-cut < 9:
                raise ValueError("Run with --seconds 8 and check for a stall")
            if kind == "shelter":
                poses[name] = sidewalk(batch, cut)
            else:
                poses[name] = measure(batch, *VIEWS[kind], cut)
        except ValueError as e:
            raise ValueError(f"{name} {e}") from e
        covered.extend(batch)
        metrics[name] = summarize(batch)
    if offset != len(rows):
        raise ValueError("Unaccounted frames")
    # The brake and restart intervals are disjoint. Only report streaks
    # and rolling windows within a take, never across excluded frames.
    overall = summarize(covered)
    for key in ("slowest_60", "longest_late_run", "gpu"):
        del overall[key]
    return dict(poses=poses, overall=overall, takes=metrics)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("folder", type=Path, help="Meridian run folder containing summary.json")
    print(json.dumps(verify(parser.parse_args().folder), indent=2))
