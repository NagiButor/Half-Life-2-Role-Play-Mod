"""Spatial checks on the four 3-second jets in rpm_lab_heat.

Compare the same camera with and without emitters. Keep the background
and exposure drift in the measurement. A clear background, missing
effect or displaced camera must not pass as well-behaved refraction.
"""
import argparse
import json
from pathlib import Path
import re

import numpy as np

from meridian_fixture import read_fixture

TOUR = Path(__file__).with_name("meridian_heat.txt")
STEPS = tuple(re.findall(r"\becho BENCH_(\w+)", TOUR.read_text(encoding="utf-8")))
PAIRS = {"near": "dry", "repeat": "dry", "far": "faroff", "mist": "mistbase",
         "nightnear": "nightdry", "night": "nightoff"}
# Project the offsets of make_heat_lab at 480 px focal length. The two
# outer columns have an opaque rail in front at x = 302.5 / 977.5.
COLUMNS = {"heat_out": 303, "heat_in": 528, "steam_out": 752, "steam_in": 977}


def measure(views):
    result = {}
    for name, baseline in PAIRS.items():
        background = views[baseline]
        delta = np.abs(views[name].astype(np.float32) - background)
        row = dict(drift=float(delta[200:440, 152:207].mean()),
                   contrast=float(background[214:420, 190:1080].std()))
        for key, x in COLUMNS.items():
            def mean(left, right, top, bottom):
                return float(delta[top:bottom, x+left:x+right].mean())

            # Even a 45-degree steam card cannot reach 69 pixels to
            # either side. The largest corner is 48*sqrt(2)*480/512.
            outside = (mean(-88, -69, 205, 310) + mean(69, 88, 205, 310)) / 2
            row[key] = dict(body=mean(-25, 25, 257, 371), spill=outside,
                            rail=mean(-2, 2, 309, 410))
        result[name] = row
    return result


def check(result):
    errors = []
    for name, row in result.items():
        # Low contrast in fog is intentional. Judge the misted bank
        # relative to the same bank with the air pass off, below.
        if name == "mist":
            continue
        minimum = 1 if name.startswith("night") else 3
        if row["contrast"] < 2 * minimum:
            errors.append(f"{name} missing background bars")
        drift = row["drift"]
        for key, x in COLUMNS.items():
            jet = row[key]
            if jet["body"] < drift + minimum:
                errors.append(f"{name} missing {key}")
            if jet["spill"] > drift + 1.6:
                errors.append(f"{name} oversized {key}")
            if x in (303, 977) and jet["rail"] > drift + 2:
                errors.append(f"{name} foreground rail moved through {key}")
    for key in COLUMNS:
        if result["mist"][key]["body"] >= result["far"][key]["body"] * 0.65:
            errors.append(f"{key} lost attenuation against misted background")
    return errors


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("run", type=Path)
    data = measure(read_fixture(parser.parse_args().run, "rpm_lab_heat", STEPS))
    print(json.dumps(data, indent=2))
    errors = check(data)
    if errors:
        raise SystemExit("\n".join(errors))
