"""Verify Meridian's precipitation tours against live client diagnostics.

The status of the particle collections, the cover probe and the final
photographs are complementary. Passing these checks alone does not show
that a material is visible or that the motion looks natural.
"""
import argparse
from collections import defaultdict
import json
from pathlib import Path
import re

LABEL = re.compile(r"\bBENCH_([a-zA-Z0-9_]+)\b")
EVENT = re.compile(r"\[(precip-\w+)\]\s*([^\[\r\n]*)")
FIELD = re.compile(r"(\w+)=([^\s\]]+)")


def events(log):
    """The first diagnostic can share a line with getpos or BENCH_."""
    steps = defaultdict(list)
    current = None
    for line in log.splitlines():
        if line.lstrip().startswith("[tour]"):
            continue  # a timing echo contains the *previous* command
        mark = LABEL.search(line)
        if mark:
            current = mark.group(1)
        if current:
            for key, values in EVENT.findall(line):
                steps[current].append((key, dict(FIELD.findall(values))))
    return dict(steps)


def last_poll(rows):
    """Get one snapshot, even when condebug flushes its records out of order."""
    live, stats, timing = {}, {}, {}
    latest = max((int(data["frame"]) for key, data in rows
                  if key == "precip-layers" and "frame" in data), default=None)
    for kind, data in rows:
        if latest is not None and data.get("frame") != str(latest):
            continue
        if kind == "precip-layers":
            stats = data
            if latest is None:  # Legacy reports have no stable frame identifier.
                live, timing = {}, {}
        elif kind == "precip-live":
            name = data.get("layer") or data["child"]
            live[name.removeprefix("hl2rpm_")] = data
        elif kind == "precip-timing":
            timing = data
    return stats, live, timing


def require(ok, msg):
    if not ok:
        raise ValueError(msg)


def layers(steps, check=True):
    report = {}
    required = {"drizzle": "rain", "rain": "rain", "storm": "rain_storm",
                "black": "rain_storm", "dark": "rain", "snow": "snow",
                "snowdark": "snow", "ash": "ash", "inside": None, "clearend": None}
    for name, expected in required.items():
        info, live, timing = last_poll(steps.get(name, ()))
        counts = {k: int(v["active"]) for k, v in live.items()}
        main = live.get(expected, {})
        shader = main.get("shader")
        report[name] = dict(active=counts, shader=shader, cp3=float(main.get("cp3", 0)),
                            hits=int(timing.get("taken", 0)))
        if not check:
            continue
        require(info.get("mask") == "15", f"{name}: not all four PCF parents are available")
        if not expected:
            require(not live, f"{name}: emitter still attached indoors or in dry weather")
            continue
        require(counts.get(expected, 0) > 0, f"{name}: missing {expected}")
        require(0 < report[name]["cp3"] <= 1, f"{name}: invalid acceptance fraction")
        for parent in ("rain", "rain_storm", "snow", "ash"):
            if parent != expected:
                require(not counts.get(parent), f"{name}: unexpected second emitter {parent}")
        if expected.startswith("rain"):
            require(shader == "DEFERRED_PCFRAIN", f"{name}: wrong trail material {shader}")
            spray = expected + "_impact_04"
            require(counts.get(spray, 0) > 0, f"{name}: no spray")
            require(live[spray].get("shader") == "DEFERRED_SPRITECARD",
                    f"{name}: sprite lighting bypassed on {spray}")
            veil = expected + "_outer_mist"
            require(live.get(veil, {}).get("shader") == "DEFERRED_UNLIT_FX",
                    f"{name}: missing atmosphere on {veil}")
            if expected == "rain_storm":
                plume = spray + "b"
                require(live.get(plume, {}).get("shader") == "DEFERRED_SPRITECARD",
                        f"{name}: missing atmosphere on {plume}")
            require(report[name]["hits"] > 0, f"{name}: empty spray queue")
            require(timing.get("overflow") == "0", f"{name}: overflow")
        else:
            require(shader == "DEFERRED_SPRITECARD", f"{name}: wrong sheet material {shader}")
    if check:
        require(report["drizzle"]["cp3"] < report["rain"]["cp3"], "No drizzle modulation")
        require(report["drizzle"]["active"]["rain"] < report["rain"]["active"]["rain"],
                "Drizzle and rain have the same number of drops or are reversed")
    return report


def cover(steps, check=True):
    report = {}
    for suffix in ("ice", "wet"):
        for stage in ("exposed", "close", "closed"):
            k = stage + suffix
            rows = steps.get(k, ())
            traces = [v for t, v in rows if t == "precip-track"]
            require(len(traces) == 1, f"{k}: expected exactly one traversal sample")
            trace = {f: int(n) for f, n in traces[0].items()}
            report[k] = trace
            if not check:
                continue
            require((trace["x"], trace["y"], trace["z"]) == (56, 0, 204),
                    f"{k}: tracking the wrong volume")
            require(140 <= trace["frames"] <= 149, f"{k}: expected 2.45 s at 60 Hz")
            require(trace["through"] == 0, f"{k}: visible particles passed through cover")
            if stage == "exposed":
                require(not trace["covered"] and trace["free"] > 0,
                        f"{k}: no live particles in the unoccluded control")
            elif stage == "close":
                require(0 < trace["covered"] < trace["frames"], f"{k}: canopy did not move")
            else:
                require(trace["covered"] == trace["frames"] and not trace["free"],
                        f"{k}: canopy is not fully shut")
        for stage, opened in (("exposed", True), ("steady", False)):
            k = stage + suffix
            probes = {int(v["y"]): v for t, v in steps.get(k, ()) if t == "precip-probe"}
            for y, sky in ((0, opened), (394, not opened)):
                p = probes.get(y)
                require(p and p["direct"] == p["open"] == str(int(sky)),
                        f"{k}: stale roof cache at y={y}")
                if not sky:
                    require(abs(float(p["top"]) - 204) <= 2, f"{k}: wrong roof height")
                    require(int(p["drops"]) == int(p["splashes"]) == 0,
                            f"{k}: precipitation inside closed bay")
    return report


def density(steps, check=True):
    report = {}
    levels = {"auto": .8, "steady": .8, "lite": .4, "medium": .8,
              "heavy": 1, "original": 1, "again": .8, "storm": .624}
    for name in (*levels, "stop", "simple", "disable", "stormoff", "out"):
        require(name in steps, f"{name}: missing step")
        _, live, _ = last_poll(steps[name])
        parent = "rain_storm" if name == "storm" else "rain"
        data = live.get(parent, {})
        cp = float(data.get("cp3", 0))
        count = int(data.get("active", 0))
        report[name] = dict(active=count, cp3=cp)
        if not check:
            continue
        if name in levels:
            require(abs(cp - levels[name]) < .01 and count > 0,
                    f"{name}: quality slider not applied to {parent}")
            require(data["shader"] == "DEFERRED_PCFRAIN", f"{name}: unexpected shader")
        else:
            require(not live, f"{name}: concurrent or disabled particle rain")
    if check:
        require(report["lite"]["active"] < report["medium"]["active"] < report["heavy"]["active"],
                "Particle counts do not follow the quality slider")
    return report


SURFACE = re.compile(r"\brain ([\d.]+) wet ([\d.]+) \(target ([\d.]+)\) puddles ([\d.]+)")
PATH = re.compile(r"\bprecipitation rain PCF enabled (\d+) mesh active (\d+) ready (\d+) snow ([\d.]+)")


def surfaces(log, labels, check=True):
    """State at the beginning of each shot, before the next server tick."""
    report = {}
    for section in re.split(r"\[tour\][^\n]*\n", log):
        label = LABEL.search(section)
        state, mode = SURFACE.search(section), PATH.search(section)
        if not label or not state:
            continue
        rain, film, target, pools = map(float, state.groups())
        report[label[1]] = dict(rain=rain, film=film, target=target, pools=pools,
                                 snow=float(mode[4]) if mode else None)
        if check:
            require(mode and mode.groups()[:3] == ("1", "0", "1"),
                    f"{label[1]}: wrong precipitation route")
            require(0 <= pools <= film <= 1 and 0 <= rain <= 1, f"{label[1]}: invalid surface reservoirs")
    if not check:
        return report
    require(set(labels) == set(report), f"Incomplete surface readback {set(labels) ^ set(report)}")
    if "residual" in labels:
        for key in ("wait", "slow", "road"):
            s = report[key]
            require(s["rain"] == .25 and s["target"] == .45 and s["film"] == .45 and s["pools"] == 0,
                    f"{key}: a sustained drizzle flooded the street")
        require(.45 < report["last"]["film"] <= .85 and report["last"]["pools"] > 0,
                "Puddles did not develop under steady rain")
        peak, residue = report["lower"], report["residual"]
        require(peak["film"] > .94 and peak["pools"] > .1, "Ground did not saturate in storm")
        require(residue["pools"] >= peak["pools"] - .04 and residue["film"] > .92,
                "Drizzle instantly dried out the storm")
        require(report["sunny"]["film"] < report["dry"]["film"], "Ground did not dry in sunshine")
    else:
        require(report["dry"]["film"] == 0 and report["light"]["film"] < .46,
                "Expected a dry start followed by drizzle")
        require(.65 < report["rise"]["film"] <= .85, "Ordinary rain overshot its wetness target")
        require(report["peak"]["rain"] == 1 and report["night"]["pools"] > report["peak"]["pools"],
                "Standing water did not accumulate during storm")
        mix = report["ice"]
        require(0 < mix["snow"] < .85 and 0 < mix["rain"] < .75, "Missing mixed rain and snow")
        require(report["fallen"]["rain"] == 0 and report["fallen"]["snow"] == .85,
                "Mixed phase did not end in snow")
        end = report["last"]
        require(end["rain"] == end["snow"] == 0 and 0 < end["pools"] <= end["film"] < 1,
                "Water should remain after skies clear and dry gradually")
    return report


def check_sight_camera(log, shots=28):
    # The dev tour restores its own angle on a shot without setang. Verify
    # the actual angles reported by getpos, including the second shot of
    # each pair. The first read is from the initial control position.
    poses = re.findall(r"(?m)^setpos [-.\d ]+;setang ([-.\d]+) ([-.\d]+) [-.\d]+", log)
    require(shots in (14, 28) and len(poses) >= shots, "Missing sightline camera readbacks")
    expected = [value for value in (180, 0, 0, 0, 22, 0, 0) for _ in range(2)] * 2
    for idx, (a, b) in enumerate(poses[1:shots]):
        delta = (float(b) - expected[idx] + 180) % 360 - 180
        require(abs(float(a) + 1.0) <= 0.02 and abs(delta) <= 0.02, f"Lost camera angle after shot {idx + 1}")


def sightlines(steps, check=True):
    """Judge rain beyond the portal and particles inside the room separately."""
    result = {}
    require("rstreet2" in steps or "sstreet2" in steps, "No complete street control")
    for prefix, kind in (("r", "rain"), ("s", "snow")):
        if not any(key.startswith(prefix) for key in steps):
            continue
        base = 0
        for name in ("street", "open", "pane", "wall", "angle", "far", "near"):
            key = prefix + name + "2"
            rows = steps.get(key, ())
            stats, layers_live, _ = last_poll(rows)
            probes = {int(data["x"]): data for event, data in rows if event == "precip-probe"}
            require(set(probes) == {-172, 116}, f"{key}: missing inside or outside probe")
            indoor, outdoor = probes[-172], probes[116]
            inside = int(indoor["drops"]) + int(indoor["splashes"])
            outside = int(outdoor["drops"])
            cp3 = float(layers_live.get(kind, {}).get("cp3", 0))
            if name == "street":
                base = cp3
            frames = int(outdoor.get("frames", 1))
            present = int(outdoor.get("present", int(outside > 0)))
            result[key] = dict(density=cp3, inside=inside, outside=outside, frames=frames, present=present)
            if not check:
                continue
            require(stats.get("mask") == "15", f"{key}: particle configuration missing")
            for probe, expected in ((indoor, "0"), (outdoor, "1")):
                require(probe["direct"] == probe["open"] == expected, f"{key}: roof visibility")
            require(frames >= 12 and frames == int(indoor.get("frames", 0)), f"{key}: short sample")
            require(inside == 0 and int(indoor.get("present", 0)) == 0, f"{key}: wet inside the room")
            if name == "wall":
                require(not layers_live and not outside, f"{key}: emission behind brick")
            else:
                require(base > 0 and abs(base - cp3) < 0.01, f"{key}: faded emission at window")
                require(outside > 0, f"{key}: no particles outside")
                require(present >= 0.98 * frames, f"{key}: unstable outside layer")
    return result


def turning(steps, check=True):
    """Look away from a far window and back without unloading the street."""
    result = {}
    for prefix, kind in (("r", "rain"), ("s", "snow")):
        for name in ("inside", "away", "reverse", "turn", "back", "measure"):
            key = prefix + name
            rows = steps.get(key, ())
            _, live, _ = last_poll(rows)
            samples = {int(p["x"]): p for event, p in rows if event == "precip-probe"}
            require(set(samples) == {-172, 116}, f"{key}: missing probes")
            rate = float(live.get(kind, {}).get("cp3", 0))
            result[key] = dict(cp3=rate, drops=int(samples[116]["drops"]))
            if check:
                require(abs(rate - (0.8 if prefix == "r" else 0.85)) < 0.01,
                        f"{key}: stopped emitting during a turn")
                require(result[key]["drops"] > 0, f"{key}: lost the outside layer")
                require(samples[-172]["drops"] == samples[-172]["splashes"] == "0",
                        f"{key}: precipitation in the room")
    return result


def mist_cover(steps, check=True):
    """Inspect the centres of airborne mist and fine ground spray separately."""
    out = {}
    for view in ("street", "glass", "arch", "dark", "closed", "outside"):
        for cover_on in (0, 1):
            key = view + str(cover_on)
            rows = steps.get(key, ())
            _, systems, _ = last_poll(rows)
            out[key] = {}
            for part, shader in (("outer_mist", "DEFERRED_UNLIT_FX"),
                                 ("impact_04b", "DEFERRED_SPRITECARD")):
                name = "rain_storm_" + part
                # Skip the first poll as the volume moves to the next station.
                polls = [r for event, r in rows if event == "precip-mist"
                         and r["name"] == "hl2rpm_" + name][1:]
                count = sum(int(r["live"]) for r in polls)
                under = sum(int(r["below"]) for r in polls)
                out[key][part] = dict(centres=count, below=under)
                if check:
                    require(systems.get(name, {}).get("shader") == shader,
                            f"{key}: wrong atmosphere on {name}")
                    require(count > 0, f"{key}: no observations of {name}")
                    if cover_on:
                        require(under == 0, f"{key}: {name} crossed cover")
    return out


def spray_geometry(steps, check=True):
    """Read the measured height of spray sheets on flat paving. 1 HU ~ 1 inch."""
    result = {}
    for name in ("front", "foot", "lite", "std", "level", "fixed", "walls", "timed", "after"):
        rows = steps.get(name, ())
        stats, _, _ = last_poll(rows)
        reports = [q for event, q in rows if event == "precip-spray"
                   and q.get("frame") == stats.get("frame")]
        require(len(reports) == 1, f"{name}: expected one spray sample at the end")
        data = reports[0]
        result[name] = {k: float(data[k]) for k in ("samples", "mean", "peak", "high", "low", "missed", "rise")}
        if check:
            m = result[name]
            require(m["samples"] > 0, f"{name}: no live spray")
            require(0 < m["mean"] <= 6.0, f"{name}: detached spray")
            require(m["high"] <= m["samples"] * 0.02, f"{name}: high spray")
            require(m["low"] + m["missed"] <= max(1, m["samples"] * 0.04), f"{name}: off surface")
    return result


def canopy_edge(steps, check=True):
    """At y=-392 the stock station checkpoint starts to shelter the road."""
    summary = {}
    for name in ("begin", "sky", "lip", "lookup", "surf", "floor",
                 "walk", "scan", "side", "back", "day"):
        probes = [q for event, q in steps.get(name, []) if event == "precip-probe"]
        require(len(probes) == 8, f"{name}: expected eight shelter probes")
        require({int(q["y"]) for q in probes} == set(range(-354, -411, -8)), f"{name}: missing row")
        for q in probes:
            x, y = int(q["x"]), int(q["y"])
            key = f"{x}/{y}"
            sky = int(q["direct"])
            top = float(q["top"])
            visible = int(q["present"])
            out = summary.setdefault(key, dict(frames=0, present=0, top=top, sky=sky))
            out["frames"] += int(q["frames"])
            out["present"] += visible
            if check:
                require(x in (-1867, -1856, -1845) and int(q["z"]) == 104 and float(q["radius"]) == 4,
                        f"{name} {key}: wrong probe position")
                require(int(q["frames"]) > 10, f"{name} {key}: short measurement")
                require(sky == int(y > -392), f"{name} {key}: stock gate geometry changed")
                require(int(q["open"]) == sky and (top < 104) == bool(sky),
                        f"{name} {key}: edge disagrees with direct trace")
                # Under the lip, a four-unit cylinder can straddle the
                # outside. Further in, a single visible frame is a leak.
                if y <= -402:
                    require(visible == 0, f"{name} {key}: sheltered particles")
    if check:
        require(len(summary) == 24, "expected three lateral positions")
        require(sum(q["present"] for k, q in summary.items() if k.endswith("/-386")) > 0,
                "no exposed particles at the lip")
    return summary


def inspect(run, check=True):
    if not (run / "summary.json").is_file():
        choices = list(run.glob("*/summary.json"))
        require(len(choices) == 1, f"Expected one complete tour in {run}")
        summary = choices[0]
        run = summary.parent
    tour = json.loads((run / "summary.json").read_text(encoding="utf-8"))
    log = (run / "hl2rpm" / "console.log").read_text(encoding="latin1")
    require(tour.get("mode") == "960m", "Expected the 960m profile")
    require(tour["images"] and len(tour["images"]) == len(tour["steps"]),
            "Incomplete screenshot tour")
    for image in tour["images"]:
        require((run / image).is_file(), f"Missing frame {image}")
    samples = events(log)
    if tour["map"] == "rpm_lab_awning":
        if "street0" in samples:
            return mist_cover(samples, check)
        if "rreverse" in samples:
            return turning(samples, check)
        if check:
            check_sight_camera(log, len(tour["steps"]))
        return sightlines(samples, check)
    if tour["map"] in ("rpm_lab_canopy", "rpm_lab_skylight"):
        return cover(samples, check)
    require(tour["map"] == "d1_trainstation_02", "Unexpected map")
    labels = [s["label"] for s in tour["steps"]]
    if "lip" in labels and "lookup" in labels:
        return canopy_edge(samples, check)
    if "fixed" in labels and "foot" in labels:
        return spray_geometry(samples, check)
    if "residual" in labels or "paving" in labels:
        return surfaces(log, labels, check)
    if "lite" in labels:
        # Disabled effects produce no diagnostic, so include empty epochs.
        for s in tour["steps"]:
            samples.setdefault(s["label"], [])
        return density(samples, check)
    return layers(samples, check)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("run", type=Path)
    parser.add_argument("--reference", action="store_true", help="Report without acceptance limits")
    opt = parser.parse_args()
    print(json.dumps(inspect(opt.run, not opt.reference), indent=2))
