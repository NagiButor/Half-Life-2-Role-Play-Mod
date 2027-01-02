"""Brush and entity construction for the Relocation campaign.

All dimensions are in Hammer units. Each map is produced as an editable
VMF. Structural walls, decoration and brush entities have separate APIs so
detail work cannot inadvertently change a level's portal graph.
"""
from __future__ import annotations

from dataclasses import dataclass
from itertools import groupby
import math
from pathlib import Path
import sys
import zlib
from typing import Iterable, Sequence

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
from source_vmf import Level, section

ND = "tools/toolsnodraw"
SKY = "tools/toolsskybox"
CLIP = "tools/toolsplayerclip"
NPC_CLIP = "tools/toolsnpcclip"
TRIGGER = "tools/toolstrigger"
BLOCKLIGHT = "tools/toolsblocklight"
BLACK = "tools/toolsblack"
SIDES = ("top", "bottom", "west", "east", "north", "south")
CARDINAL = ("east", "north", "west", "south")


def scalar(value):
    if not isinstance(value, (int, float)):
        return str(value)
    if not math.isfinite(value):
        raise ValueError("non-finite brush coordinate")
    return "0" if abs(value) < 0.000005 else f"{value:.5f}".rstrip("0").rstrip(".")


def vec(v):
    return " ".join(map(scalar, v))


def sub(a, b):
    return tuple(x-y for x, y in zip(a, b))


def cross(a, b):
    x, y, z = a
    i, j, k = b
    return y*k-z*j, z*i-x*k, x*j-y*i


def dot(a, b):
    return sum(x*y for x, y in zip(a, b))


def unit(v):
    length = math.sqrt(dot(v, v))
    if length < 0.00001:
        raise ValueError("degenerate face")
    return tuple(x / length for x in v)


@dataclass(frozen=True)
class Surface:
    name: str
    u: float = .25
    v: float = .25
    sx: float = 0
    sy: float = 0
    fit: tuple[int, int] | None = None
    align: bool = False
    rotate: bool = False
    period: tuple[int, int] | None = None


def fit(name, width=512, height=512, repeats=1, vtiles=1):
    """Fit a whole material (or a known number of tiles) across the face."""
    return Surface(name, fit=(width*repeats, height*vtiles))


# Actual image bounds in the mounted HL2 textures. The remainder is black
# packing, not an intentional recess around a doorway. Coordinates are
# exclusive on the right and bottom. Do not trim the source VTF itself.
PANEL_RECTS = {
    # material                     width height   left  top  right bottom
    "glass/glasswindow010b":        (256, 512,     0, 106, 256, 512),
    "glass/glasswindow010c":        (256, 512,     0, 106, 256, 512),
    "glass/glasswindow026a":        (128, 256,     0,  16, 128, 256),
    "metal/metaldoor001a":          (512, 512,    32,  48, 480, 512),
    "metal/metaldoor005a":          (512, 512,    32,  64, 480, 512),
    "metal/metaldoor028b":          (256, 512,     0,  64, 224, 512),
    "metal/metaldoor042a":          (256, 512,     0,  64, 224, 512),
    "wood/wooddoor038a":           (256, 512,     0,  64, 224, 512),
    "wood/wooddoor048a":           (256, 512,     0,  64, 224, 512),
}


def fitted_panel(name):
    """Register a single stock door or window just inside its jambs.

    Keep a small bilinear guard even on edges which wrap back into the
    empty band. The UV shift still wraps by the *whole* texture size.
    """
    w, h, left, top, right, bottom = PANEL_RECTS[name]
    border = 3 if min(w, h) >= 256 else 2
    return Surface(name, sx=left+border, sy=top+border,
                   fit=(right-left-2*border, bottom-top-2*border), period=(w, h))


def sides(default=ND, **kwargs):
    if not set(kwargs) <= set(SIDES):
        raise KeyError(set(kwargs) - set(SIDES))
    return tuple(kwargs.get(k, default) for k in SIDES)


def axes(material, n, face):
    t = material if isinstance(material, Surface) else Surface(material)
    # Local right and down, looking at the face from the playable side.
    if abs(n[2]) > .707:
        u, v = (1, 0, 0), (0, -1, 0)
        if t.align or t.fit:
            if abs(n[0]) > abs(n[1]):
                u = unit((abs(n[2]), 0, -n[0] * (1 if n[2] > 0 else -1)))
            else:
                v = unit((0, -abs(n[2]), n[1] * (1 if n[2] > 0 else -1)))
    else:
        if t.align or t.fit:
            u = unit((-n[1], n[0], 0))
            v = unit(cross(u, n))
        elif abs(n[0]) > abs(n[1]):
            u, v = (0, 1 if n[0] > 0 else -1, 0), (0, 0, -1)
        else:
            u, v = (-1 if n[1] > 0 else 1, 0, 0), (0, 0, -1)
    if t.rotate:
        u, v = v, tuple(-x for x in u)

    def axis(direction, scale, shift, size, period):
        if size:
            points = [dot(direction, p) for p in face]
            scale = (max(points)-min(points)) / size
            if scale <= 1e-5:
                raise ValueError(f"invalid UV span for {t.name}")
            # Hammer stores the written scale. Use that same number when
            # locating a small cropped panel far from the map origin.
            if period:
                scale = float(scalar(scale))
                if not scale:
                    raise ValueError(f"panel below VMF precision for {t.name}")
            shift -= min(points)/scale
            # Keep offsets small for Hammer's texture properties.
            shift %= period or size
        return f"[{vec(direction)} {scalar(shift)}] {scalar(scale)}"
    fw, fh = t.fit or (None, None)
    pu, pv = t.period or (None, None)
    return t.name, axis(u, t.u, t.sx, fw, pu), axis(v, t.v, t.sy, fh, pv)


# Named, spring-return controls use the current map's motion and I/O
# when a City 27 checkpoint is restored. Never put this on a latch,
# inventory container, quest switch or the persistent state of a door.
MOMENTARY = "rpm_motion:momentary"


def outputs(*events):
    """Connections is a multi-map. Repeated OnTrigger etc. must survive."""
    rows = ["connections", "{"]
    for event, target, command, param, delay, times in events:
        text = ",".join((target, command, str(param), scalar(delay), str(times)))
        if any(k in text for k in ('"', "\n", "\r")):
            raise ValueError(text)
        rows.append(f'\t"{event}" "{text}"')
    return "\n".join(rows + ["}"])


def out(event, target, command="Trigger", param="", delay=0, times=-1):
    return event, target, command, param, delay, times


SILL = 5


def window_cuts(windows, *passages):
    """Include the stone below each glazed opening in the cut in the wall.

    A sill sitting at the exact height of the surrounding plaster
    produces two coplanar faces in the finished BSP. Leave room for its
    full thickness, while keeping doors and arches at their own datum.
    """
    cuts = [(left, right, glass-SILL, head) for left, right, glass, head in windows]
    return sorted(cuts+list(passages))


def wall(m, axis, line, a, c, z0, z1, material, holes=()):
    """A load-bearing ribbon with non-overlapping doors or windows.

    Each opening is (left, right, sill, head) along the given axis.
    Preserve actual cuts in the walls for VIS, sunlight and AI traces.
    """
    def span(start, stop, low, high):
        if stop == start or low == high:
            return
        if start > stop or low > high:
            raise ValueError((axis, line, start, stop, low, high))
        if axis == "x":
            m.structural((start, line[0], low), (stop, line[1], high), material)
        else:
            m.structural((line[0], start, low), (line[1], stop, high), material)

    cursor = a
    for left, right, sill, top in holes:
        if not (cursor <= left < right <= c and z0 <= sill < top <= z1):
            raise ValueError((axis, line, cursor, left, right, c, sill, top))
        span(cursor, left, z0, z1)
        span(left, right, z0, sill)
        span(left, right, top, z1)
        cursor = right
    span(cursor, c, z0, z1)


class District(Level):
    def __init__(self, sky="sky_day01_01"):
        super().__init__(sky)
        self.detail = []
        self.props = set()
        self.materials = set()
        self.static_count = self.dynamic_count = self.detail_count = 0
        self._boxes = set()
        self._lights = []
        self._nodes = set()
        self._node_zones = {}

    def polyhedron(self, faces, materials, lightmap, *, first_side=(), side_ids=None):
        if len(faces) != len(materials):
            raise ValueError((len(faces), materials))
        verts = sorted({tuple(p) for f in faces for p in f})
        center = tuple(sum(c)/len(verts) for c in zip(*verts))
        parts = []
        for face, material in zip(faces, materials):
            a, b, c = face[:3]
            # Source face points run clockwise as viewed from outside.
            n = unit(cross(sub(c, a), sub(b, a)))
            if dot(n, sub(center, a)) > 0:
                b, c = c, b
                n = tuple(-x for x in n)
            if (dot(n, sub(center, a)) >= -.001 or
                    any(abs(dot(n, sub(p, a))) > .002 for p in face) or
                    any(dot(n, sub(p, a)) > .002 for p in verts)):
                raise ValueError(f"non-convex solid at {center} face {face}")
            if not material:
                raise ValueError(f"missing finish at {center}")
            mat, ua, va = axes(material, n, face)
            self.materials.add(mat)
            keys = dict(id=next(self.ids), plane=f"({vec(a)}) ({vec(b)}) ({vec(c)})",
                        material=mat, uaxis=ua, vaxis=va, rotation=0,
                        lightmapscale=lightmap, smoothing_groups=0)
            if side_ids is not None:
                side_ids.append(keys["id"])
            parts.append(section("side", keys, () if parts else first_side))
        return section("solid", dict(id=next(self.ids)), parts)

    def brush(self, lo, hi, material, lightmap=16, *, top_blocks=(), side_ids=None):
        if any(a >= b for a, b in zip(lo, hi)):
            raise ValueError(f"invalid extents {lo} {hi}")
        x, y, z = lo
        a, b, c = hi
        floor = [(x, y, z), (a, y, z), (a, b, z), (x, b, z)]
        roof = [(i, j, c) for i, j, _ in floor]
        faces = [roof, floor]
        for i in (3, 1, 2, 0):
            k = (i+1) % 4
            faces.append([floor[i], floor[k], roof[k], roof[i]])
        mats = material if isinstance(material, (tuple, list)) else [material]*6
        return self.polyhedron(faces, mats, lightmap, first_side=top_blocks, side_ids=side_ids)

    def prism(self, plane, coords, a, b, mat, lightmap=16, edge=None):
        """Extrude a convex cross section along the remaining axis."""
        if a >= b or plane not in ("xy", "xz", "yz"):
            raise ValueError((a, b, plane))
        def point(u, v, d):
            if plane == "xy":
                return u, v, d
            return (u, d, v) if plane == "xz" else (d, u, v)
        caps = [[point(*p, d) for p in coords] for d in (a, b)]
        edges = [[caps[0][i-1], caps[0][i], caps[1][i], caps[1][i-1]] for i in range(len(coords))]
        sides_ = edge if isinstance(edge, (tuple, list)) else [edge or mat]*len(edges)
        return self.polyhedron([*caps, *edges], [mat, mat, *sides_], lightmap)

    def structural(self, lo, hi, material, lm=16, *, side_ids=None):
        self._place(lo, hi, material, lm, True, side_ids)

    def trim(self, lo, hi, material, lm=16):
        self._place(lo, hi, material, lm, False)

    def _place(self, lo, hi, mat, lm, structural, side_ids=None):
        key = (*lo, *hi)
        if key in self._boxes:
            raise ValueError(f"duplicate brush {key}")
        self._boxes.add(key)
        solid = self.brush(lo, hi, mat, lm, side_ids=side_ids)
        (self.solids if structural else self.detail).append(solid)

    def finish(self):
        if self.detail:
            self.detail_count += len(self.detail)
            self.entity("func_detail", children=self.detail)
            self.detail = []

    def girder(self, plane, start, end, a, b, breadth, mat, lm=24):
        """A beam centred on two attachment points, parallel to one plane."""
        dx, dy = unit(sub(end, start))
        u = -dy*breadth/2
        v = dx*breadth/2
        x, y = start
        i, j = end
        poly = [(x-u, y-v), (x+u, y+v), (i+u, j+v), (i-u, j-v)]
        self.detail.append(self.prism(plane, poly, a, b, mat, lm))

    def entity(self, name, origin=None, *, children=(), events=(), **kwargs):
        if events:
            children = [*children, outputs(*events)]
        # A cable end has no successor. Writing an empty target explicitly
        # makes Hammer flag it as a broken link in Check for Problems.
        if name in ("keyframe_rope", "move_rope") and kwargs.get("NextKey") == "":
            del kwargs["NextKey"]
        pos = list(map(scalar, origin)) if origin is not None else None
        super().entity(name, pos, children=children, **kwargs)

    def prop(self, model, at, yaw=0, *, kind="static", solid=6, name="", angles=None, **kwargs):
        if not model.startswith("models/"):
            model = f"models/{model}.mdl"
        if kind == "static" and (name or "events" in kwargs):
            raise ValueError(f"interactive static prop {model} at {at}")
        self.props.add(model)
        if kind == "static":
            self.static_count += 1
        else:
            self.dynamic_count += 1
        if name:
            kwargs["targetname"] = name
        self.entity("prop_"+kind, at, model=model, solid=solid, angles=vec(angles or (0, yaw, 0)), **kwargs)

    def node(self, *at, zone="public"):
        """Declare the walkable NPC zone for this Hammer node ID."""
        if at in self._nodes:
            raise ValueError(f"duplicate node {at}")
        self._nodes.add(at)
        self._node_zones.setdefault(zone, []).append(len(self._nodes))
        self.entity("info_node", at, nodeid=len(self._nodes))

    def lamp(self, at, rgb, intensity, radius=300, **kwargs):
        self._lights.append(at)
        self.entity("light", at, _light=vec([*rgb, intensity]), _lightHDR="-1 -1 -1 1",
                    _lightscaleHDR=1, _quadratic_attn=1, _linear_attn=0, _constant_attn=0,
                    _distance=radius, **kwargs)

    def write(self, path):
        self.finish()
        # Source accepts an old .ain if the BSP map version stays the same,
        # even when a passage is narrower or a node has moved. Use a stable,
        # positive revision that survives tools parsing numbers as float32.
        payload = "\n".join((self.sky, *self.solids, *self.entities))
        if self.mixed_lights:
            payload += '\n"_meridian_hybrid" "1"'
        revision = (zlib.crc32(payload.encode("ascii")) & 0xFFFFFF) or 1
        super().write(path, revision=revision)
        return {"revision": revision, "world": len(self.solids), "detail": self.detail_count, "entities": len(self.entities),
                "static": self.static_count, "other_props": self.dynamic_count, "nodes": len(self._nodes),
                "node_zones": self._node_zones, "displacements": payload.count("\tdispinfo\n"),
                "materials": sorted(self.materials), "models": sorted(self.props)}
