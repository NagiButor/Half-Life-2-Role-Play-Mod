"""Laundry above the common yard. The rig spans the gap between the
two iron winches on the tenement gallery. All measurements are HU.
"""
from __future__ import annotations

from math import cos, sin, tau
import numpy as np

import cloth


MODEL = "models/city27/washline"
FABRIC = "materials/models/city27/linen"
FILES = cloth.files(MODEL, FABRIC)
SPAN = 536
# distance to first pin, width, drop, cloth, set of the folds, lean
CUTS = (
    (37, 42, 49, 1, .74, 5),
    (99, 94, 104, 0, 1.32, 10),
    (208, 95, 105, 0, .48, 18),
    (325, 39, 54, 2, 1.91, 9),
    (375, 37, 39, 3, -.8, 6),
    (453, 51, 62, 1, 2.53, 12),
)


def weave():
    y, x = np.mgrid[0:256, 0:512]
    colors = np.array(((221, 218, 199), (77, 101, 124), (171, 162, 145), (161, 86, 67)))
    rgb = colors[x//128].astype(float)
    rng = np.random.default_rng(617)
    u = x % 128
    selvedge = ((u < 7) | (u > 120) | (y < 7) | (y > 248))
    rgb[selvedge] *= .83
    bands = ((y >= 211) & (y < 222)) | ((y >= 228) & (y < 231))
    rgb[bands & (x < 128)] = (119, 143, 159)
    rgb[bands & (x >= 128)] = (222, 210, 179)
    rgb[(x >= 256) & (x < 384) & ((u % 12) < 2)] *= .79
    grain = (.987 + .025*np.sin(u*2.17) - .021*np.sin(y*2.24) + rng.normal(0., .038, x.shape))
    fabric = np.full((256, 512, 4), 255, np.uint8)
    fabric[:, :, :3] = np.clip(rgb*grain[:, :, None], 0, 255)
    fabric[0:5, 0:128, :3] = (93, 88, 67)
    fabric[0:5, 128:256, :3] = (172, 138, 83)
    return fabric


def sag(x):
    return -22*4*x*(SPAN-x)/(SPAN*SPAN)


def mesh():
    points, tex, tris = [], [], []

    def grid(w, h, f, reverse=False):
        base = len(points)
        for j in range(h+1):
            for i in range(w+1):
                xyz, uv = f(i/w, j/h)
                points.append(xyz)
                tex.append(uv)
                if i and j:
                    a = base+(j-1)*(w+1)+i-1
                    b, c, d = a+1, a+w+1, a+w+2
                    tris.extend(((a, d, b), (a, c, d)) if reverse else ((a, b, d), (a, d, c)))

    def wire(u, v):
        return (u*SPAN, .55*sin(v*tau), sag(u*SPAN)+.55*cos(v*tau)), (.07 + .06*u, .009)
    grid(40, 5, wire)

    # The cloth is gripped at the hem, with a catenary between pins.
    # Each edge has its own lean to break the silhouette along the yard.
    for start, width, h, k, p, lean in CUTS:
        def sheet(u, v):
            x = start + width*u
            x += v*(sin(p+u*4)*1.9+2.6*sin(v*3+p))
            phi = tau*(3.18*u+.11*v)+p
            y = lean*v*v + sin(phi)*(.92+3*v) + .77*sin(phi*1.65+v)
            z = sag(x)-1.8*sin(u*tau*.5) - h*v
            z += v*(1.4*sin(phi+2)+1.5*cos(u*13+p)+2.5*u+4*sin(p))
            return (x, y, z), ((k+.03+.94*u)/4, .03+.96*v)
        for back in (True, False):
            grid(14 if width>55 else 10, 5, sheet, back)
        for offset in (2, width-2):
            x = start+offset
            grid(4, 1, lambda u, v: ((x+.92*cos(u*tau), 1.35*sin(u*tau),
                                        sag(x)+2-5*v), (.34+.08*u, .009)), True)
    pos = np.array(points)
    faces = np.array(tris)
    a, b, c = pos[faces].transpose(1, 0, 2)
    normals = np.cross(b-a, c-a)
    n = np.zeros_like(pos)
    for i in range(3):
        np.add.at(n, faces[:, i], normals)
    length = np.linalg.norm(n, axis=1)
    if length.min() < 1.e-6:
        raise ValueError("Zero area along a hem")
    return pos, n/length[:, None], np.array(tex), faces


def build(work, game, bindir, env):
    cloth.build(work, game, bindir, env, MODEL, FABRIC, mesh(), weave())
