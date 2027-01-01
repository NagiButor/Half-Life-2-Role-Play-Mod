"""Daylight panels, working lights and visibility brushes on the retail BSPs.

Use meridian.py at 1920 x 1080, 960m and FOV 90 on d1_trainstation_03
(meridian_plate.txt) and ep2_outland_06 (meridian_shutter.txt).
Pass both resulting run directories here. These are fixed timestep scenes,
not benchmarks. Compare motion, window frames and the skyline visually too.
"""
import argparse
import json
from pathlib import Path
import re

import numpy as np

from meridian_fixture import read_fixture


def samples(root, bsp, route):
    script = Path(__file__).with_name(f"meridian_{route}.txt").read_text(encoding="utf-8")
    labels = tuple(re.findall(r"\becho BENCH_(\w+)", script))
    if not labels or len(set(labels)) != len(labels):
        raise ValueError("Missing or ambiguous camera markers")
    return read_fixture(root, bsp, labels, size=(1920, 1080))


def panels(views):
    """Compare four lites across both axes, outside the metal muntins."""
    result = {}
    for name, xs, ys in (("front", (892, 1025), (369, 681)), ("side", (889, 1007), (306, 711))):
        for time in (("Day", "Night", "Rain", "Back") if name == "front" else ("Day", "Night")):
            frame = views[name + time]
            values = [float(np.median(frame[y-9:y+9, x-13:x+13])) for y in ys for x in xs]
            if max(values) - min(values) > 12:
                raise ValueError(f"Inconsistent backing at {name}{time}: {values}")
            result[name + time] = round(sum(values) / len(values), 2)
        if not (8 < result[name + "Night"] < 75 and result[name + "Day"] > 175):
            raise ValueError(f"Expected a lit day and dim night at {name}")
    for time in ("Day", "Night", "Rain", "Back"):
        result["tube" + time] = round(float(np.percentile(views["tube" + time][370:485, 1032:1165], 96)), 2)
    if (abs(result["frontBack"] - result["frontDay"]) > 8
            or not result["frontNight"] < result["frontRain"] < result["frontDay"]):
        raise ValueError("Daylight failed to track weather or time")
    if (result["tubeDay"] < 180 or min(result["tube" + t] for t in ("Night", "Rain", "Back"))
            < .85 * result["tubeDay"]):
        raise ValueError("Powered stairwell light dimmed with the sky")
    return result


def shutter(views):
    """The dark seal fades away to reveal a lit interior. Check both ends."""
    values = {sky + pose: float(np.median(views[sky + pose][496:550, 900:938]))
              for sky in ("mist", "rain", "clear", "night") for pose in ("Closed", "Fade", "Open")}
    if values["mistClosed"] < 104 or values["rainClosed"] < 32:
        raise ValueError("Garage seal missing atmospheric scattering")
    if not values["mistClosed"] - 8 < values["mistFade"] < values["mistOpen"] + 8:
        raise ValueError("Fog discontinuity during portal fade")
    for sky in ("clear", "night", "rain"):
        a, b, c = (values[sky + p] for p in ("Closed", "Fade", "Open"))
        if not (a + 9 < b < c - 5 and c > 55):
            raise ValueError(f"Portal does not open smoothly in {sky}: {a}, {b}, {c}")
    return values


def shell(views):
    # Keep the core, translucent ring and unobstructed sky separate.
    # Moving texture layers and bolts make a single-pixel test unreliable.
    result = {}
    for view in ("mistHill", "distantControl", "mistReturn", "clearHill", "rainHill", "nightHill"):
        image = views[view]
        sky = float(np.median(image[242:403, 932:1006]))
        dark = float(np.percentile(image[305:393, 487:857], 7))
        core = float(np.percentile(image[344:378, 642:729], 92))
        result[view] = {"contrast": round(sky - dark, 2), "light": round(core - sky, 2)}
    control = result["distantControl"]
    if control["contrast"] < 48 or control["light"] < 25:
        raise ValueError("Missing sky model or failed atmospheric bypass control")
    for key in ("mistHill", "mistReturn"):
        if not (-4 < result[key]["contrast"] < .38 * control["contrast"] and result[key]["light"] > 5):
            raise ValueError("High-contrast shell or lost electric core in fog")
    if not 8 < result["rainHill"]["contrast"] < result["clearHill"]["contrast"] < control["contrast"]:
        raise ValueError("Shell failed to follow visibility across rain and clear air")
    if min(result[key]["light"] for key in ("clearHill", "rainHill", "nightHill")) < 20:
        raise ValueError("Lost the luminous centre of the portal")
    return result


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("stairs", type=Path)
    parser.add_argument("garage", type=Path)
    args = parser.parse_args()
    stairs = samples(args.stairs, "d1_trainstation_03", "plate")
    garage = samples(args.garage, "ep2_outland_06", "shutter")
    print(json.dumps({"panels": panels(stairs), "shutter": shutter(garage), "shell": shell(garage)}, indent=2))


if __name__ == "__main__":
    main()
