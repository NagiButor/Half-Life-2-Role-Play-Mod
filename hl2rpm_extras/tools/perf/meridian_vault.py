"""Check the second coast tunnel using a 1080p Meridian capture and console.log.

This checks the rolloff at the roof transition. Inspect motion, the road
edges and materials off the centre line separately.
"""
import argparse
import json
from pathlib import Path
import re

import numpy as np
from PIL import Image


def path_check(log):
    # getpos runs before setpos takes effect. The first map-fog control
    # therefore reports the last step, not the control position.
    poses = re.findall(r"(?m)^setpos 1306\.000000 (\d+)\.000000 1418\.000000;"
                       r"setang (-?[\d.]+) ([\d.]+) 0\.000000", log)
    steps = [int(y) for y,p,r in poses
             if abs(float(p)+7) < .02 and abs(float(r)-81) < .02 and int(y) != 2240]
    if steps != list(range(2090,2291,20)):
        raise ValueError("Missing or out-of-order getpos records at the tunnel")
    if not re.search(r"temporal input 1440x810 history 1920x1080",log):
        raise ValueError("Expected the 960m profile with TAAU at 75 percent")


def measure(read):
    road, vault = [], []
    for i in range(21):
        frame = read(i)
        if frame.shape != (1080,1920):
            raise ValueError("Expected a 1920 by 1080 luminance plane")
        road.append(float(np.percentile(frame[375:832,490:1382],99)))
        vault.append(float(np.percentile(frame[60:448,220:1654],95)))
    return {"entrance":road[:11], "ceiling":max(vault), "disabled":road[11],
            "map":road[12], "fog":road[13], "rain":road[14], "night":road[15:17],
            "clear":road[18], "fused":road[19], "native":road[20]}


def check(values):
    faults = []
    opening = values["entrance"]
    if min(opening) < 82 or max(opening) > 148 or np.ptp(opening) > 22:
        faults.append("aperture fades or blows out under cover")
    if values["ceiling"] > 13:
        faults.append("daylight on the covered vault")
    if max(values["night"]) > 14:
        faults.append("daytime controller colour survives into night")
    if not 15 < values["rain"] < 126 or not 32 < values["fog"] < 162:
        faults.append("wet weather lost the visible distance cue")
    if values["disabled"] + 42 >= values["clear"] or values["map"] < 85:
        faults.append("map fog controls are missing or ineffective")
    if np.ptp([values[k] for k in ("clear","fused","native")]+opening[-1:]) > 16:
        faults.append("clear, fused or native path mismatch")
    return faults


def report(folder):
    log = (folder/"console.log").read_text(errors="replace")
    path_check(log)
    sequence = re.findall(r"Wrote 'screenshots/(d2_coast_05\d{4}\.jpg)'",log)
    if len(sequence) != 21 or len(set(sequence)) != 21:
        raise ValueError("Capture one full coast vault tour with 21 distinct frames")

    def read(i):
        with Image.open(folder/"screenshots"/sequence[i]) as pic:
            return np.asarray(pic.convert("L"))

    return measure(read)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("folder",type=Path,help="Game folder containing screenshots and console.log")
    values = report(parser.parse_args().folder)
    print(json.dumps(values))
    problems = check(values)
    if problems:
        raise SystemExit("\n".join(problems))
