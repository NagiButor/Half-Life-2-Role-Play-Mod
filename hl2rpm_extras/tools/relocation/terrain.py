"""Hammer terrain for City 27. Work in plant survey coordinates, in HU.

The parameter space is a flat continuous sheet with road lines and UVs.
A cross section maps each vertex to its actual XYZ. Props and the AI graph
use the resulting triangles, never a second evaluation of the height field.
Sealing, the underside of a culvert and playable boundaries are the
responsibility of the individual location, not of the displacement skin.
"""
from __future__ import annotations

from collections import defaultdict
import math

from architecture import scalar, section, sides, vec


def clamp(a):
    return max(0.0, min(1.0, a))


def ramp(a, b, x):
    f = clamp((x - a) / (b - a))
    return f * f * (3 - 2 * f)


def curve(x, knots):
    """Cubic Hermite spline through (position, level, grade) survey marks."""
    if x <= knots[0][0]:
        return knots[0][1]
    for (a, y0, s0), (b, y1, s1) in zip(knots, knots[1:]):
        if x <= b:
            d = b - a
            f = (x - a) / d
            return y0 + (y1 - y0) * f*f*(3 - 2*f) + d*f*(1-f) * ((1-f)*s0 - f*s1)
    return knots[-1][1]


def footprint(a, b, c):
    return (b[0]-a[0])*(c[1]-a[1]) - (b[1]-a[1])*(c[0]-a[0])


def triangles(rows):
    # Match the alternating diagonals in CCoreDispInfo::BuildTriBLtoTR
    # and BuildTriTLtoBR. A fixed diagonal puts feet in the air on banks.
    for j, (lo, hi) in enumerate(zip(rows, rows[1:])):
        for i in range(len(lo) - 1):
            a, b, c, d = lo[i], lo[i+1], hi[i+1], hi[i]
            if (i + j) & 1:
                yield a, b, d
                yield d, b, c
            else:
                yield a, b, c
                yield a, c, d


def displacement(power, origin, rows):
    """Encode one top face. Row 0 runs from SW to SE in the unbent sheet."""
    n = 1 << power
    attributes = dict(power=power, startposition=f"[{vec(origin)}]",
                      flags=0, elevation=0, subdiv=0)
    up = " ".join(["0 0 1"] * (n + 1))
    faces = " ".join(["9"] * (2*n))
    fields = {k: {} for k in ("normals", "distances", "offsets", "offset_normals",
                              "alphas", "triangle_tags")}
    for j, row in enumerate(rows):
        r = f"row{j}"
        fields["normals"][r] = fields["offset_normals"][r] = up
        fields["distances"][r] = " ".join(scalar(p[2] - origin[2]) for p, _, _ in row)
        fields["offsets"][r] = " ".join(vec(offset) for _, offset, _ in row)
        fields["alphas"][r] = " ".join(str(alpha) for _, _, alpha in row)
        if j < n:
            fields["triangle_tags"][r] = faces
    blocks = [section(k, values) for k, values in fields.items()]
    blocks.append(section("allowed_verts", {"10": " ".join(["-1"] * 10)}))
    return section("dispinfo", attributes, blocks)


class Ground:
    """A fitted sheet of equal-power displacements with rectangular omissions."""
    BIN = 256

    def __init__(self, m, columns, rows, project, finish, *, base=-512, power=3):
        if power not in (2, 3) or len(columns) < 2 or len(rows) < 2:
            raise ValueError("Expected at least one power 2 or 3 patch")
        for marks in (columns, rows):
            if not all(a < b for a, b in zip(marks, marks[1:])):
                raise ValueError("Unordered survey marks")
        self.faces = defaultdict(list)
        self.count = 0
        self.min_z, self.max_z = math.inf, -math.inf
        seen = {}
        n = 1 << power
        for t, u in zip(rows, rows[1:]):
            for l, r in zip(columns, columns[1:]):
                style = finish(l, r, t, u)
                if style is None:
                    continue
                mat, paint, lm = style
                if not 1 <= lm <= 128 or max(u-t, r-l) > lm * 124:
                    raise ValueError(f"Displacement lightmap at {(l, t)} requires splitting")
                grid = []
                for j in range(n + 1):
                    row = []
                    y = t + (u-t)*j/n
                    for i in range(n + 1):
                        x = l + (r-l)*i/n
                        key = x, y
                        if key not in seen:
                            pt = tuple(round(v, 4) for v in project(x, y))
                            if (len(pt) != 3 or not all(abs(v) < 16384 for v in pt)
                                    or pt[2] < base):
                                raise ValueError(f"Bad vertex at {key}: {pt}")
                            seen[key] = pt
                            self.min_z = min(self.min_z, pt[2])
                            self.max_z = max(self.max_z, pt[2])
                        pt = seen[key]
                        alpha = round(255 * clamp(paint(x, y) if paint else 0))
                        row.append((pt, (pt[0]-x, pt[1]-y, 0), alpha))
                    grid.append(row)
                for tri in triangles([[p for p, _, _ in row] for row in grid]):
                    if footprint(*tri) < (r-l) * (u-t) / (8 * n*n):
                        raise ValueError(f"Terrain fold at {tri}")
                    self._index(tri)
                info = displacement(power, (l, t, base), grid)
                m.solids.append(m.brush((l, t, base-8), (r, u, base), sides(top=mat),
                                        lm, top_blocks=[info]))
                self.count += 1

    def _index(self, tri):
        xx, yy, _ = zip(*tri)
        for i in range(math.floor(min(xx)/self.BIN), math.floor(max(xx)/self.BIN)+1):
            for j in range(math.floor(min(yy)/self.BIN), math.floor(max(yy)/self.BIN)+1):
                self.faces[i, j].append(tri)

    def height(self, x, y):
        """Exact full-detail height along a vertical ray. Never bridge a hole."""
        p = x, y
        for a, b, c in self.faces.get((math.floor(x/self.BIN), math.floor(y/self.BIN)), ()):
            d = footprint(a, b, c)
            u = footprint(p, b, c) / d
            v = footprint(a, p, c) / d
            w = 1 - u - v
            if min(u, v, w) >= -1.e-7:
                return u * a[2] + v * b[2] + w * c[2]
        raise ValueError(f"No ground under {p}")

    def point(self, x, y, lift=0):
        return x, y, round(self.height(x, y) + lift, 3)
