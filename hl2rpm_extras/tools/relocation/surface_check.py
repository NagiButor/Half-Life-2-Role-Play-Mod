"""Audit rendered brush polygons in uncompressed Source BSP v20/v21 files.

Run on *the packaged map*. VBSP clips or removes many overlapping VMF
brushes, while separate brush entities can still have competing faces.
These are spatial candidates. Dynamic models are at rest. Check their
I/O states and verify visibility from a player camera before fixing.

Requires Shapely 2 and numpy. No game or texture mounts needed.
"""
from __future__ import annotations

from argparse import ArgumentParser
from hashlib import sha256
from collections import Counter, defaultdict
from dataclasses import dataclass
import json
from math import isfinite
from pathlib import Path
import re
import struct


def dot(a, b):
    return sum(x*y for x, y in zip(a, b))


@dataclass(slots=True)
class Face:
    index: int
    model: str
    mat: str
    normal: tuple
    depth: float
    verts: list
    uv: tuple
    size: tuple
    source: int = -1

    def describe(self):
        return [self.index, self.model, self.mat, self.source]

    def at(self, point):
        return (dot(self.uv[:3], point)+self.uv[3],
                dot(self.uv[4:7], point)+self.uv[7])


def slivers(faces):
    """Find edges clipped down to a line by BSP subdivision, before lighting.

    A collapsed winding can have many long edges. A test of vertex count
    or shortest edge alone misses it. Use the signed area in the dominant
    plane, relative to a local origin to avoid cancellation far from zero.
    """
    issues = []
    for face in faces:
        verts = face.verts
        k = max(range(3), key=lambda i: abs(face.normal[i]))
        a, b = (k+1) % 3, (k+2) % 3
        first = verts[0]
        twice = sum((p[a]-first[a])*(q[b]-first[b]) - (p[b]-first[b])*(q[a]-first[a])
                    for p, q in zip(verts[1:], verts[2:]))
        area = abs(twice / (2*face.normal[k]))
        if area >= .1:
            continue
        ranges = [(min(axis), max(axis)) for axis in zip(*verts)]
        if area and area >= .001 * max(hi-lo for lo, hi in ranges):
            continue
        issues.append(dict(face=face.describe(), area=round(area, 7),
                           at=[round((a+b)*.5, 3) for a, b in ranges]))
    return issues


class Map:
    def __init__(self, path: Path):
        self.path = path
        self.data = path.read_bytes()
        ident, version = struct.unpack_from("<4si", self.data)
        if ident != b"VBSP" or version not in (20, 21):
            raise ValueError(f"{path}: expected a Source v20/v21 BSP")
        self.entities = {}
        for block in bytes(self.read(0)).decode("latin1").split("}"):
            e = dict(re.findall(r'"([^"]*)"\s*"([^"]*)"', block))
            if e.get("model", "").startswith("*"):
                self.entities[e["model"]] = e
        self.names = bytes(self.read(43))
        self.tbl = [i for i, in self.rows(44, "i")]
        self.tex = [(self.string(idx).lower(), (w, h)) for idx, w, h in self.rows(2, "12xiii8x")]
        self.info = list(self.rows(6, "16fii"))
        self.v = list(self.rows(3, "3f"))
        self.edges = list(self.rows(12, "2H"))
        self.surf = [item for item, in self.rows(13, "i")]
        self.planes = list(self.rows(1, "4f4x"))
        self.models = list(self.rows(14, "9f3i"))

    def string(self, idx):
        offset = self.tbl[idx]
        return self.names[offset:self.names.index(b"\0", offset)].decode("latin1")

    def read(self, index):
        a, n, ver, cc = struct.unpack_from("<4i", self.data, 8 + 16*index)
        if a < 0 or n < 0 or a+n > len(self.data) or cc != 0:
            raise ValueError(f"{self.path}: invalid or compressed lump {index}")
        return memoryview(self.data)[a:a+n]

    def rows(self, index, fmt):
        return struct.iter_unpack("<"+fmt, self.read(index))

    def irradiance(self, index, hdr=True):
        """Read the primary style, flat part of a ColorRGBExp32 face lightmap.

        Use max RGB for the test of absent light. Indirect light is not
        required on every luxel of a recessed edge or sill.
        """
        faces = (self.read(58) if hdr else None) or self.read(7)
        light = self.read(53 if hdr else 8)
        base = index*56
        offset, = struct.unpack_from("<i", faces, base+20)
        x, y = struct.unpack_from("<ii", faces, base+36)
        if offset == -1:
            return
        end = offset+4*(x+1)*(y+1)
        if offset < 0 or min(x, y) < 0 or end > len(light):
            raise ValueError(f"Invalid lightmap for face {index} in {self.path}")
        for r, g, b, power in struct.iter_unpack("<BBBb", light[offset:end]):
            yield max(r, g, b) * (2.0 ** power)

    def faces(self, hdr=False):
        lump = self.read(58 if hdr else 7)
        if hdr and not lump:
            lump = self.read(7)
        for mi, model in enumerate(self.models):
            key = f"*{mi}"
            ent = self.entities.get(key, {})
            origin = tuple(map(float, ent.get("origin", "0 0 0").split()))
            name = "world" if mi == 0 else key+":"+ent.get("targetname", ent.get("classname", "?"))
            first, num = model[-2:]
            if first < 0 or num < 0 or (first+num)*56 > len(lump):
                raise ValueError(f"Invalid face range in {name}")
            for i in range(first, first+num):
                plane, _, start, count, tex, disp = struct.unpack_from("<HBxihhh", lump, i*56)
                if count < 3 or tex < 0 or disp >= 0:
                    continue
                info = self.info[tex]
                # sky2d, sky, nodraw and skip are not painted architectural surfaces.
                if info[16] & (2 | 4 | 128 | 512) or info[17] < 0:
                    continue
                mat, size = self.tex[info[17]]
                if mat.startswith("tools/") or ent.get("classname", "").startswith("trigger_"):
                    continue
                # BSPZIP can give the same source material different names for
                # neighbouring local cubemaps. UV coordinates still have to match.
                mat = re.sub(r"^maps/[^/]+/(.+)_-?\d+_-?\d+_-?\d+$", r"\1", mat)
                n = self.planes[plane]
                # SDK VBSP stores the already oriented plane index. dface.side
                # describes its side of the splitting plane, not a second flip.
                normal = n[:3]
                depth = n[3] + dot(normal, origin)
                verts = [self.v[self.edges[abs(e)][e < 0]] for e in self.surf[start:start+count]]
                if not all(isfinite(t) for v in verts for t in v):
                    raise ValueError(f"Invalid face {i}")
                uv = list(info[:8])
                if any(origin):
                    verts = [tuple(a+b for a, b in zip(v, origin)) for v in verts]
                    uv[3] -= dot(uv[:3], origin)
                    uv[7] -= dot(uv[4:7], origin)
                source = struct.unpack_from("<i", lump, i*56+44)[0]
                yield Face(i, name, mat, normal, depth, verts, tuple(uv), size, source)

def axis(n):
    return max(range(3), key=lambda i: abs(n[i]))


def project(f):
    from shapely import Polygon
    k = axis(f.normal)
    return Polygon([(v[(k+1) % 3], v[(k+2) % 3]) for v in f.verts])


def lift(f, uv):
    k = axis(f.normal)
    p = [0., 0., 0.]
    p[(k+1) % 3], p[(k+2) % 3] = uv
    p[k] = (f.depth - dot(f.normal, p)) / f.normal[k]
    return p


def texture_jump(a, b, line):
    if a.mat != b.mat or a.uv == b.uv or min(a.size) <= 0:
        return 0.
    # Interior samples distinguish a different repeat count even when
    # the two ends happen to land on the same texel.
    error = 0.
    for t in (0., .38197, 1.):
        pt = lift(a, line.interpolate(t, normalized=True).coords[0])
        for x, y, n in zip(a.at(pt), b.at(pt), a.size):
            error = max(error, abs((x-y+n/2) % n - n/2))
    return error


def audit(faces, gap=.26, min_area=.04):
    """Compare like-facing polygons including oblique surfaces.

    Centred low intervals are scanned on a sorted depth array, independent
    of the axis used for polygon intersection. Opposing faces at the seam
    between two volumes cannot both be front facing.
    """
    from shapely import STRtree
    groups = defaultdict(list)
    for f in faces:
        groups[tuple(round(c, 4) for c in f.normal)].append(f)
    issues = []
    for group in groups.values():
        group.sort(key=lambda f: f.depth)
        if len(group) < 2:
            continue
        blocks = []
        start = 0
        for j in range(1, len(group)):
            if group[j].depth-group[j-1].depth > gap:
                if j > start+1:
                    blocks.append(group[start:j])
                start = j
        if start+1 < len(group):
            blocks.append(group[start:])
        for rows in blocks:
            polys = [project(f) for f in rows]
            for i, p in enumerate(polys):
                if not p.is_valid:
                    # A duplicate or folded edge can survive chopping.
                    polys[i] = p.buffer(0)
            left, right = STRtree(polys).query(polys)
            for i, j in zip(left, right):
                if i >= j:
                    continue
                a, b = rows[i], rows[j]
                d = b.depth - a.depth
                if d > gap or abs(dot(a.normal, b.normal)-1) > 1e-5:
                    continue
                same = a.mat == b.mat
                p, q = polys[i], polys[j]
                if p.is_empty or q.is_empty:
                    continue
                l, s, r, t = p.bounds
                m, u, h, v = q.bounds
                overlap = min(r, h)-max(l, m), min(t, v)-max(s, u)
                touch = min(overlap) <= 0
                if touch and (not same or a.uv == b.uv or d > .002):
                    continue
                common = p.intersection(q)
                if common.is_empty:
                    continue
                size = common.area / max(map(abs, a.normal))
                delta = 0.
                if size >= min_area:
                    point = lift(a, common.representative_point().coords[0])
                    d = abs(dot(point, b.normal)-b.depth)
                    if d > gap:
                        continue
                    kind = "overlap" if d < .002 else "near"
                elif common.geom_type in ("LineString", "MultiLineString") and common.length > 3.99 and d < .002:
                    delta = texture_jump(a, b, common)
                    if delta < .75:
                        continue
                    kind = "uv"
                    size = common.length
                    point = lift(a, common.interpolate(.5, normalized=True).coords[0])
                else:
                    continue
                issues.append(dict(kind=kind, at=[round(x, 3) for x in point],
                                   n=[round(x, 5) for x in a.normal], measure=round(size, 3),
                                   gap=round(d, 5), pixels=round(delta, 3),
                                   a=a.describe(), b=b.describe()))
    return sorted(issues, key=lambda e: (e["kind"], -e["measure"], e["a"][0]))


def panel_bleed(faces):
    """A continuous UV can still land in a stock panel's black margin.

    Use *one* copy of the image per polygon. Wrapping each endpoint
    independently would miss a whole dark stripe in a repeated interval.
    Handles fragments cut by VBSP, rotated axes and moving door origins.
    """
    from architecture import PANEL_RECTS
    issues = []
    for face in faces:
        bounds = PANEL_RECTS.get(face.mat)
        if not bounds:
            continue
        w, h, left, top, right, bottom = bounds
        du, dv = zip(*(face.at(v) for v in face.verts))

        def overhang(samples, size, a, b):
            lo, hi = min(samples), max(samples)
            origin = (lo+hi)//(size*2)*size
            return max(0., origin+a-lo, hi-origin-b)

        leak = max(overhang(du, w, left, right), overhang(dv, h, top, bottom))
        if leak > .35:
            centre = [round(sum(axis)/len(axis), 3) for axis in zip(*face.verts)]
            issues.append(dict(at=centre, face=face.describe(), pixels=round(leak, 3)))
    return issues


def report(path, hdr=True, gap=.26):
    return report_map(Map(path), hdr, gap)


def report_map(bsp, hdr, gap):
    path = bsp.path
    faces = list(bsp.faces(hdr))
    issues = audit(faces, gap)
    counts = Counter(c["kind"] for c in issues)
    panels = panel_bleed(faces)
    collapsed = slivers(faces)
    if collapsed:
        counts["sliver"] = len(collapsed)
    if panels:
        counts["panel_margin"] = len(panels)
    mode = "hdr" if hdr else "ldr"
    lump = 58 if hdr and bsp.read(58) else 7
    print(path.name, mode, f"lump {lump}", len(faces), "faces", dict(counts), flush=True)
    return dict(map=path.stem, mode=mode, face_lump=lump, bsp_sha256=sha256(bsp.data).hexdigest(),
                faces=len(faces), counts=counts, candidates=issues, panels=panels, slivers=collapsed)


def audit_files(entries, out, *, both=False, ldr=False, gap=.26):
    """The same BSP can have two distinct face lists or a shared lump."""
    if not isfinite(gap) or gap < 0:
        raise ValueError("The plane tolerance must be finite and non-negative")
    jobs = {}
    for entry in entries:
        files = sorted(entry.glob("c27_*.bsp")) if entry.is_dir() else [entry]
        if not files:
            raise ValueError(f"No City 27 maps in {entry}")
        for path in files:
            key = path.stem.casefold()
            if key in jobs:
                raise ValueError(f"Two inputs would overwrite {key}.json")
            jobs[key] = path
    if not jobs:
        raise ValueError("No maps to check")
    reports = []
    for path in jobs.values():
        bsp = Map(path)
        for hdr in ((True, False) if both else (not ldr,)):
            result = report_map(bsp, hdr, gap)
            folder = out / result["mode"] if both else out
            folder.mkdir(exist_ok=True, parents=True)
            dest = folder / (path.stem+".json")
            dest.write_text(json.dumps(result, ensure_ascii=False, indent=1)+"\n", encoding="utf-8")
            reports.append(dest)
    return reports


if __name__ == "__main__":
    parser = ArgumentParser(description=__doc__)
    parser.add_argument("maps", type=Path, nargs="+")
    parser.add_argument("--out", type=Path, required=True)
    modes = parser.add_mutually_exclusive_group()
    modes.add_argument("--ldr", action="store_true")
    modes.add_argument("--both", action="store_true",
                       help="Check HDR and LDR against the same bytes and write into hdr/ and ldr/")
    parser.add_argument("--gap", type=float, default=.26)
    args = parser.parse_args()
    audit_files(args.maps, args.out, both=args.both, ldr=args.ldr, gap=args.gap)