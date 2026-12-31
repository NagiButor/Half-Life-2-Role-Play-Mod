"""Compare the same receiver below a glass and a steel roof in the running game.

Feed each summary.json produced by meridian_precip_roofs.txt. Use the
authored view at 16:9, FOV 90. Ratios allow for JPEG quantization.
"""
import argparse
import json
from pathlib import Path

from PIL import Image


def metrics(report):
    report = Path(report)
    info = json.loads(report.read_bytes())
    if len(info["images"]) != len(info["steps"]):
        raise ValueError("expected one shot per step")
    files = {s["label"]: report.parent / file for s, file in zip(info["steps"], info["images"])}

    def ratio(k, channel, bounds=(0.39, 0.485, 0.67, 0.665)):
        with Image.open(files[k]) as view:
            w, h = view.size
            if abs(w / h - 16 / 9) > 0.002:
                raise ValueError("use 16:9 like the original view")
            crop = view.convert("RGB").getchannel(channel).crop(
                tuple(round(d * b) for d, b in zip((w, h, w, h), bounds)))
            histogram = crop.histogram()
            return sum(histogram[128:]) / sum(histogram)

    return {
        op: dict(
            exposure=ratio(op + "exposure", "R"),
            outside=ratio(op + "exposure", "R", (0.12, 0.78, 0.31, 0.85)),
            pools=ratio(op + "pools", "G"),
            skylight=ratio(op + "sky", "G"),
        ) for op in ("shut", "open", "return")
    }


def verify(results, glass):
    for op, m in results.items():
        def expect(name, target):
            if abs(m[name] - target) > 0.02:
                raise ValueError(f"{op} {name} = {m[name]:.4f}, expected {target}")

        expect("exposure", int(op == "open"))
        expect("skylight", int(glass or op == "open"))
        expect("outside", 1)
        if op == "open":
            if m["pools"] < 0.08:
                raise ValueError("no standing water when the opening is clear")
        else:
            expect("pools", 0)


def main():
    cli = argparse.ArgumentParser(description=__doc__)
    cli.add_argument("--steel", required=True, type=Path, help="rpm_lab_canopy summary.json")
    cli.add_argument("--glass", required=True, type=Path, help="rpm_lab_skylight summary.json")
    args = cli.parse_args()
    for source, glazed in ((args.steel, False), (args.glass, True)):
        results = metrics(source)
        print(source, json.dumps(results, indent=2))
        verify(results, glazed)


if __name__ == "__main__":
    main()
