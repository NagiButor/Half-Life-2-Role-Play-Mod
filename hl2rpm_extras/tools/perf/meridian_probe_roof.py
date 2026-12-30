"""Check the two approaches in meridian_probe_roof.txt in a real game log."""
import argparse
from pathlib import Path
import re


def shelter(log: str) -> dict[str, tuple[int, int, int]]:
    # Commands sample the previous rendered view before placing the camera.
    # Use the echo itself. The tour's quoted copies of the commands can
    # contain exactly the same label on multiple lines.
    marker = re.compile(r"^BENCH_(\w+)", re.MULTILINE)
    labels = list(marker.finditer(log))
    targets = ("under", "from_bridge", "from_street", "return",
               "night", "night_bridge", "night_same")
    samples = {}
    for a, b in zip(labels, labels[1:]):
        label = a.group(1)
        if label not in targets:
            continue
        data = log[a.end():b.start()]
        matches = re.findall(r"\[deferred\] PCC mode=2, probe=(\d+)/\d+, source=([^\r\n,]+),"
                             r"[^\r\n]+previous=0, weight=1\.000, timed=1, requested=2", data)
        origins = re.findall(r"\[deferred\] origin=\((-?\d+) (-?\d+) (-?\d+)\)", data)
        if (len(matches) != 1 or len(origins) != 1 or matches[0][0] == "0"
                or matches[0][1] == "none" or label in samples):
            raise ValueError(f"Expected one settled time-of-day probe for {label}")
        samples[label] = tuple(map(int, origins[0]))
    missing = set(targets) - samples.keys()
    if missing:
        raise ValueError(f"Missing steps: {sorted(missing)}")
    for group in (("under", "return", "night"),
                  ("from_bridge", "from_street", "night_bridge", "night_same")):
        if len({samples[i] for i in group}) != 1:
            raise ValueError(f"Route or time changed the origin: {samples}")
    if samples["under"] == samples["from_street"]:
        raise ValueError("The bridge deck and the open street shared one probe")
    return samples


def check_handoffs(log: str, *, mounts_only=False) -> list[str]:
    """Check the material registry on a trip, then the lit views unless in draft."""
    missing = re.search(r"CMaterial::PrecacheVars:\s+error loading vmt file for "
                        r"((?:materials/)?maps/[^\r\n]+)", log.replace("\\", "/"), re.I)
    if missing:
        raise ValueError(f"Missing BSP material on transition: {missing[1]}")
    marker = re.compile(r"\[deferred\] (c27_\w+): VRAD hybrid, (\d+) of (\d+) cubemap probes have textures")
    rows = list(marker.finditer(log))
    route = [row[1] for row in rows]
    if len(set(route)) < 2:
        raise ValueError("Need a map transition in the captured game log")
    for n, row in enumerate(rows):
        segment = log[row.end():rows[n+1].start() if n+1 < len(rows) else None]
        samples = re.findall(r"Synced (\d+) env_cubemap probes \((\d+) have baked ToD cubemaps\)", segment)
        total = int(row[3])
        if not samples or total == 0 or any(int(a) != total for a, b in samples):
            raise ValueError(f"{row[1]}: expected {total} registered probes, got {samples}")
        if mounts_only:
            continue
        if row[2] != row[3] or any(int(b) != total for a, b in samples):
            raise ValueError(f"{row[1]}: expected {total} baked probes, got {samples}")
        views = re.findall(r"\[probe-view\] f\d+ combined=\d first=(\S+) second=(\S+)", segment)
        textures = [name for pair in views for name in pair if name != "-"]
        if not textures:
            raise ValueError(f"{row[1]}: no local views, enable r_deferred_probe_trace 1")
        for texture in textures:
            path = texture.replace("\\", "/").lower()
            if not path.startswith(f"maps/{row[1]}/fplus_tod/"):
                raise ValueError(f"{row[1]}: unexpected time-of-day texture {texture}")
    return route


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("log", type=Path)
    checks = parser.add_mutually_exclusive_group()
    checks.add_argument("--handoffs", action="store_true",
                        help="Check City-27 door travel with r_deferred_probe_trace 1")
    checks.add_argument("--mounts", action="store_true",
                        help="Check BSP material loads and probe counts on draft or mixed maps")
    args = parser.parse_args()
    try:
        log = args.log.read_text(encoding="utf-8", errors="replace")
        if args.handoffs or args.mounts:
            print(" -> ".join(check_handoffs(log, mounts_only=args.mounts)))
            raise SystemExit(0)
        selection = shelter(log)
    except ValueError as e:
        parser.error(str(e))
    print(f"Under the bridge {selection['under']}, street {selection['from_street']}")
