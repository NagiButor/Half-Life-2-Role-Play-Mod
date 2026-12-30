"""Check walking routes and scheduled carriage services in the shipped BSPs."""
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
        if "rpm_t" not in raw.lower() and "rpm_d_ride_" not in raw.lower():
            continue
        e = dict(re.findall(r'^[ \t]*"([^"]+)"\s*"([^"]*)"', raw, re.M))
        kind = e.get("classname")
        if kind not in ("trigger_changelevel", "info_landmark", "trigger_transition", "info_target"):
            continue
        lm = e.get("landmark" if kind == "trigger_changelevel" else "targetname", "")
        if kind == "info_target":
            if not re.fullmatch("rpm_d_ride_[a-z0-9_]+_entry", lm, re.I):
                continue
            lm = lm[:-len("_entry")]
        if not re.fullmatch(r"rpm_t[0-9]+|rpm_d_ride_[a-z0-9_]+", lm, re.I):
            continue
        record = entities.setdefault(lm,{})
        if kind in record:
            raise ValueError(f"Multiple {kind} for {lm} in {path}")
        record[kind] = e
    return entities


def _brush(entity):
    return bool(re.fullmatch(r"\*[1-9][0-9]*", entity.get("model","")))


def _origin(entity, label):
    p = entity.get("origin","").split()
    if len(p) != 3 or not all(isfinite(float(v)) for v in p):
        raise ValueError(f"Missing or invalid {label}")
    return list(map(float,p))


def _services(banks, world, expected):
    """Inspect the scheduled departure and the separate arrival in each BSP."""
    directions = set()
    for service in world["links"].values():
        if service["kind"] != "ride":
            continue
        src, dst = (world["cells"][service[k]]["map"] for k in ("a","b"))
        # A partial audit can check just one pair of BSPs. Endpoints
        # pointing out of that set are still rejected by the final pass.
        if src not in banks or dst not in banks:
            continue
        lm = service["landmark"]
        directions.add((src,dst))
        for name, key in ((src,service["a"]), (dst,service["b"])):
            expected[name].add(lm)
            stop = banks[name].get(lm,{})
            zone = stop.get("trigger_transition",{})
            if not _brush(zone):
                raise ValueError(f"Missing transition volume for {lm} on {name}")
            # Unlike adjacent streets the two entry floors can differ.
            xy = service["anchors"][key]
            z = service["floor"][key]
            for kind, dz in (("info_landmark",48),("info_target",5)):
                origin = _origin(stop.get(kind,{}), f"{kind} for {lm} on {name}")
                if origin != [*xy,z+dz]:
                    raise ValueError(f"Misaligned {kind} for {lm} on {name}")
            out = stop.get("trigger_changelevel",{})
            if name == src:
                if (out.get("map") != dst or out.get("targetname") != lm+"_travel"
                        or not (int(out.get("spawnflags",0)) & 2)
                        or not _brush(out) or out["model"] == zone["model"]):
                    raise ValueError(f"Broken departure for {lm} from {src} to {dst}")
            elif "trigger_changelevel" in stop:
                raise ValueError(f"Departure on arrival side of {lm} on {name}")
    return directions


def validate_streets(banks, world):
    """Compare actual transition triggers, expected neighbors and global XYZ."""
    expected = {name:set() for name in banks}
    services = _services(banks, world, expected)
    for key, cell in world["cells"].items():
        src = cell["map"]
        if src not in banks:
            continue
        for link in cell["links"]:
            dst = link["to"]
            if not link["id"].startswith("t") or dst not in banks:
                continue
            # A geographic rail corridor reserves coordinates in the plan.
            # Travel is by a pair of timetabled trains with independent
            # destinations, never by touching an invisible map boundary.
            if world["links"][link["id"]]["kind"] == "rail":
                if (src,dst) not in services or (dst,src) not in services:
                    raise ValueError(f"Missing rail service between {src} and {dst}")
                continue
            lm = link["landmark"]
            expected[src].add(lm)
            here, there = banks[src].get(lm,{}), banks[dst].get(lm,{})
            out = here.get("trigger_changelevel",{})
            zone = here.get("trigger_transition",{})
            if (out.get("map") != dst or int(out.get("spawnflags",0)) & 2
                    or not _brush(out) or not _brush(zone)
                    or out["model"] == zone["model"]):
                raise ValueError(f"Broken street trigger {src} {lm} to {dst}")
            def origin(end):
                return _origin(end.get("info_landmark",{}), f"street anchor {lm} between {src} and {dst}")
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
