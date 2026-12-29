"""Re-capture only the five Deferred slots of already checked City 27 maps."""

import argparse
import json
from pathlib import Path
import shutil

from light_campaign import Map, deferred_capture, meridian, sha
from stage_campaign import campaign_map


def refresh(bsp, previous, out, mod, stage, sdk=None, timeout=900):
    """Keep BSP, GI, graph and engine cubemaps bit-identical in a new package."""
    name = bsp.stem
    files = campaign_map(name, bsp.parent, previous)
    source = previous / name
    report = json.loads((source / "lighting.json").read_bytes())
    if sha(bsp.read_bytes()) != report["input"]:
        raise ValueError(f"Unpacked BSP changed since GI bake for {name}")
    folder = out / name
    folder.mkdir(parents=True, exist_ok=False)
    for rel, file in files.items():
        if rel.parts[0] != "maps":
            continue
        target = folder / file.relative_to(source)
        target.parent.mkdir(parents=True, exist_ok=True)
        shutil.copy2(file, target)
    current = Map(folder / "maps" / bsp.name)
    gi = folder / "maps/fpgi" / f"{name}.fpgi"
    if current.sha != report["sha256_bsp"] or sha(gi.read_bytes()) != report["gi"]["sha256"]:
        raise ValueError("Source lighting changed during copy")

    def launch(*args):
        cmd = [name, "--mod", str(mod), "--bsp", str(current.path), "--stage", str(stage),
               "--out", str(folder), "--seconds", "4", "--timeout", str(timeout), *args]
        if sdk:
            cmd.extend(["--sdk", str(sdk)])
        return meridian.run(meridian.arguments(cmd))

    report["timed"] = deferred_capture(folder, current, gi, launch)
    (folder / "lighting.json").write_text(json.dumps(report, indent=2), encoding="utf-8")
    campaign_map(name, bsp.parent, out)
    return report


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("bsp", type=Path, nargs="+", help="Original compiled BSP beside its final build report")
    parser.add_argument("--previous", type=Path, required=True, help="Checked light_campaign.py output root")
    parser.add_argument("--out", type=Path, required=True, help="Fresh per-map folders below this path")
    parser.add_argument("--mod", type=Path, required=True)
    parser.add_argument("--stage", type=Path, required=True)
    parser.add_argument("--sdk", type=Path)
    parser.add_argument("--timeout", type=int, default=900)
    args = parser.parse_args()
    for path in args.bsp:
        refresh(path.resolve(), args.previous.resolve(), args.out.resolve(), args.mod, args.stage,
                args.sdk, args.timeout)


if __name__ == "__main__":
    main()
