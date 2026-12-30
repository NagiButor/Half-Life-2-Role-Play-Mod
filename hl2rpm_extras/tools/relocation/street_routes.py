"""Check that continuous outdoor crossings have two walkable BSP endpoints."""
from __future__ import annotations

from math import isfinite
import re
import struct


def street_entities(path):
    """Only use the uncompressed entity lump of the actual staged build."""
    with path.open("rb") as f:
        header = f.read(1036)
        if len(header) != 1036 or header[:4] != b"VBSP":
            raise ValueError(f"Invalid BSP {path}")
        pos, size, _, packed = struct.unpack_from("<4I", header, 8)
        if packed or pos < 1036 or not size or pos + size > path.stat().st_size:
            raise ValueError(f"Invalid entity lump in {path}")
        f.seek(pos)
        data = f.read(size).decode("latin1")
    entities = {}
    for raw in re.findall(r"^\{\s*(.*?)^\}", data, re.M | re.S):
        if "rpm_t" not in raw.lower():
            continue
        e = dict(re.findall(r'^[ \t]*"([^"]+)"\s*"([^"]*)"', raw, re.M))
        kind = e.get("classname")
        if kind not in ("trigger_changelevel", "info_landmark", "trigger_transition"):
            continue
        lm = e.get("landmark" if kind == "trigger_changelevel" else "targetname", "")
        if not re.fullmatch("rpm_t[0-9]+", lm, re.I):
            continue
        record = entities.setdefault(lm,{})
        if kind in record:
            raise ValueError(f"Multiple {kind} for {lm} in {path}")
        record[kind] = e
    return entities


def validate_streets(banks, world):
    """Compare actual transition triggers, expected neighbors and global XYZ."""
    expected = {name:set() for name in banks}
    for key, cell in world["cells"].items():
        src = cell["map"]
        if src not in banks:
            continue
        for link in cell["links"]:
            dst = link["to"]
            if not link["id"].startswith("t") or dst not in banks:
                continue
            lm = link["landmark"]
            expected[src].add(lm)
            here, there = banks[src].get(lm,{}), banks[dst].get(lm,{})
            out = here.get("trigger_changelevel",{})
            zone = here.get("trigger_transition",{})
            if (out.get("map") != dst or int(out.get("spawnflags",0)) & 2
                    or not all(re.fullmatch(r"\*[1-9][0-9]*", e.get("model","")) for e in (out, zone))
                    or out["model"] == zone["model"]):
                raise ValueError(f"Broken street trigger {src} {lm} to {dst}")
            def origin(end):
                p = end.get("info_landmark",{}).get("origin","").split()
                if len(p) != 3 or not all(isfinite(float(v)) for v in p):
                    raise ValueError(f"Missing street anchor {lm} between {src} and {dst}")
                return list(map(float,p))
            xyz = origin(here)
            if xyz[:2] != list(link["xy"]) or xyz[2] != origin(there)[2]:
                raise ValueError(f"Misaligned street anchor {lm} on {src}")
    for src, wanted in expected.items():
        if set(banks[src]) != wanted:
            raise ValueError(f"Unpaired outdoor route at {src}")


def check_crossings(files, world):
    banks = {k:street_entities(path) for k,path in files.items()}
    validate_streets(banks,world)
    return sum(map(len,banks.values())) // 2
