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


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("log", type=Path)
    args = parser.parse_args()
    try:
        selection = shelter(args.log.read_text(encoding="utf-8", errors="replace"))
    except ValueError as e:
        parser.error(str(e))
    print(f"Under the bridge {selection['under']}, street {selection['from_street']}")
