"""Prepare a Hammer review tree using the exact assets in a compiled district.

Run on the build_campaign output before cubemap capture. Point --mount at
a new, empty directory in the editor's search path. Do not put it in a
shipping build. Only the VMF and generated City 27 art are exported.
"""

import argparse
import hashlib
import io
import json
from pathlib import Path
import re
import zipfile

from surface_check import Map


def artwork(pak, packed):
    # A sign may be used on a brush face without a model. Read the same
    # list that passed the BSPZIP round trip instead of inferring it from
    # the list of castings. Don't mount map scripts in the editor.
    for key in packed:
        if re.fullmatch(r"scripts/soundscapes_c27_[a-z0-9_]+\.txt", key):
            continue
        if not re.fullmatch(r"(?:models/city27/(?:[a-z0-9_]+/)*[a-z0-9_]+\.(?:mdl|vvd|phy|dx90\.vtx)"
                            r"|materials/(?:models/)?city27/(?:[a-z0-9_]+/)*[a-z0-9_]+\.(?:vtf|vmt))", key):
            raise ValueError(f"Unexpected editor asset: {key}")
        yield key, pak.read(key)


def review_files(bsp):
    report = json.loads(bsp.with_suffix(".report.json").read_bytes())
    source = bsp.with_suffix(".vmf")
    scene = source.read_bytes()
    compiled = Map(bsp)
    for kind, data in (("bsp", compiled.data), ("vmf", scene)):
        if hashlib.sha256(data).hexdigest() != report["sha256_"+kind]:
            raise ValueError(f"Rebuild before review. Mismatched {kind} for {bsp.stem}")
    files = {source.name: scene}
    if report.get("packed"):
        with zipfile.ZipFile(io.BytesIO(compiled.read(40))) as pak:
            files.update(artwork(pak, report["packed"]))
    return files


def prepare(bsp, mount):
    files = review_files(bsp)
    mount.mkdir(parents=True, exist_ok=False)
    for name, data in files.items():
        dest = mount/name
        dest.parent.mkdir(parents=True, exist_ok=True)
        with dest.open("xb") as out:
            out.write(data)
    return len(files)-1


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("bsp", type=Path)
    parser.add_argument("--mount", type=Path, required=True)
    args = parser.parse_args()
    count = prepare(args.bsp, args.mount)
    print(f"{args.bsp.stem}: {count} files for Hammer in {args.mount}")
