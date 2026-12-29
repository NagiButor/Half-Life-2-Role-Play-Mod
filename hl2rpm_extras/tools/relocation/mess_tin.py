"""Stair C ration served in a chipped, rolled-rim enamel mess tin.

The inventory spins the real pickup, including the underside and the foot.
Keep it shallow enough for the top view of the normal item viewer.
"""
from math import cos, sin, tau

import numpy as np

import cloth


MODEL = "models/city27/mess_tin"
ENAMEL = "materials/"+MODEL
FILES = cloth.files(MODEL, ENAMEL) + [MODEL+".phy"]

# Radius, height and V on the developed strip. Trace outwards from the
# base, around the folded lip and down to the water line.
PROFILE = ((2.36, -1.44, .018), (2.48, -1.60, .036), (2.73, -1.60, .055),
           (2.86, -1.41, .067), (3.19, -1.29, .083), (3.54, -.94, .108),
           (4.16, .48, .194), (4.42, 1.23, .236), (4.59, 1.31, .254),
           (4.63, 1.45, .27), (4.54, 1.56, .28), (4.38, 1.56, .295),
           (4.25, 1.46, .309), (4.11, 1.03, .346))
# Kidney beans partly above the broth. The flat grains and herbs live
# on the meniscus texture so a dropped bowl costs only one material.
BEANS = ((1.55, -2.3, .4, 1.), (1.8, -1.62, 1.5, .88), (2.8, -1.1, 2.1, .72),
         (2.44, 1.6, 1.7, .86), (1.74, 2.36, 2.6, .81), (-1.17, -1.97, .94, .9),
         (-.94, -.63, .3, 1.), (-2.16, -.11, 2.1, .94), (-2.93, .46, 1.7, .77),
         (-1.14, 1.36, -.67, 1.), (-2.26, 2.02, 1.4, .73), (-.22, 2.94, .67, .95),
         (.59, -.68, -.89, 1.), (.32, .93, .56, .81), (1.47, .38, .22, 1.))


def mesh(sides=40):
    vertices, normals, uv, tris = [], [], [], []

    def point(pos, normal, texture):
        vertices.append(pos)
        normals.append(normal)
        uv.append(texture)
        return len(vertices)-1

    def stitch(a, b, n):
        for j in range(n):
            tris.extend(((a+j, a+j+1, b+j+1), (a+j, b+j+1, b+j)))

    for i, (r, z, v) in enumerate(PROFILE):
        # Average the unit tangents so a wide flange cannot flatten the
        # narrow, curved part next to it.
        tangent = np.zeros(2)
        for lower, upper in ((i-1, i), (i, i+1)):
            if lower < 0 or upper >= len(PROFILE):
                continue
            dr = np.subtract(PROFILE[upper][:2], PROFILE[lower][:2])
            tangent += dr / np.linalg.norm(dr)
        nr, nz = (tangent[1], -tangent[0]) / np.linalg.norm(tangent)
        start = len(vertices)
        for j in range(sides+1):
            x, y = cos(j*tau/sides), sin(j*tau/sides)
            point((x*r, y*r, z), (x*nr, y*nr, nz), (j/sides, v))
        if i:
            stitch(start-sides-1, start, sides)

    # Independent cap vertices give the bottom and liquid flat normals.
    for top in (False, True):
        r, z, _ = PROFILE[-1 if top else 0]
        n = (0, 0, 1 if top else -1)
        u, v, size = (.5, .682, .288) if top else (.106, .775, .065)
        c = point((0, 0, z), n, (u, v))
        for j in range(sides+1):
            x, y = cos(j*tau/sides), sin(j*tau/sides)
            point((x*r, y*r, z), n, (u+size*x, v+size*y))
        for j in range(c+1, c+sides+1):
            tris.append((c, j, j+1) if top else (c, j+1, j))

    for i, (cx, cy, turn, scale) in enumerate(BEANS):
        co, si = cos(turn), sin(turn)
        tile = .062 if i % 3 else .155
        for k, (r, z, slope) in enumerate(((1., 1.017, .22), (.82, 1.143, .81), (.47, 1.20, .96))):
            start = len(vertices)
            f = (1-slope**2)**.5
            for j in range(9):
                x, y = cos(j*tau/8), sin(j*tau/8)
                dx, dy = scale*r*.416*x, scale*(r*.239*y + .07*x*x*r*r)
                point((cx+co*dx-si*dy, cy+si*dx+co*dy, z),
                      (f*(co*x-si*y), f*(si*x+co*y), slope),
                      (tile+.034*r*x, .50+.042*r*y))
            if k:
                stitch(start-9, start, 8)
        center = point((cx, cy, 1.218), (0, 0, 1), (tile, .50))
        tris.extend((center, start+j, start+j+1) for j in range(8))
    return tuple(np.asarray(a) for a in (vertices, normals, uv, tris))


def hull(sides=10):
    """A flat foot, stable contact ring and low vertex count for VPhysics."""
    points, faces = [], []
    for r, z in ((3.48, -1.60), (4.60, 1.53)):
        for j in range(sides):
            a = tau*j/sides
            points.append((r*cos(a), r*sin(a), z))
    for a in range(sides):
        b = (a+1) % sides
        faces.extend(((a, b, b+sides), (a, b+sides, a+sides)))
    for i in range(1, sides-1):
        faces.extend(((0, i+1, i), (sides, sides+i, sides+i+1)))
    p = np.array(points)
    return p, p/np.linalg.norm(p, axis=1)[:, None], np.zeros((len(p), 2)), np.array(faces)


def enamel():
    """One UV sheet for the chipped blue band, ration and stamped foot."""
    y, x = np.mgrid[0:512, 0:512]
    u, v = (x+.5)/512, (y+.5)/512
    rng = np.random.default_rng(2727)
    paint = np.full((512, 512, 3), (208., 202., 180.))
    waves = .0009*np.sin(tau*u*3) + .0006*np.cos(tau*u*7)
    seam = v + waves
    paint[(seam > .193) & (seam < .208)] = (39, 73, 94)
    paint[(seam > .217) & (seam < .222)] = (52, 89, 106)
    paint[(seam > .243) & (seam < .316)] = (32, 60, 77)
    paint[(seam > .265) & (seam < .275)] = (62, 92, 118)
    paint[(v < .068) | (v > .34)] *= .71
    paint[v < .018] *= .86
    food = (v > .36) & (u > .19)
    a, b = (u-.50)/.288, (v-.682)/.288
    distance = np.hypot(a, b)
    swirl = np.sin(13*a+7*b+np.cos(b*18))+np.sin(29*b+a*13)+np.cos(60*a-3*b)
    light = 1 + .055*swirl - .42*np.clip((distance-.78)*5, 0, 1)
    paint[food] = light[food, None]*(160., 88., 41.)
    # Barley, carrot and parsley in the liquid. Each kernel catches the
    # window light on one side and darkens the broth a little underneath.
    for count, size, color in ((350, 1.2, (201, 130, 58)), (95, 4, (215, 164, 90)),
                               (24, 6, (189, 69, 16)), (66, 2.7, (87, 94, 37))):
        for _ in range(count):
            angle = rng.uniform(0, tau)
            r = np.sqrt(rng.random())*141
            cx, cy = 256+r*cos(angle), 349+r*sin(angle)
            rad = size*rng.uniform(.5, 1.25)
            phi = rng.uniform(0, tau)
            sl = np.s_[int(cy)-10:int(cy)+11, int(cx)-10:int(cx)+11]
            dx, dy = x[sl]-cx, y[sl]-cy
            d1 = (dx*cos(phi)-dy*sin(phi))/rad
            d2 = (dx*sin(phi)+dy*cos(phi))/(.57*rad)
            inside = d1**2+d2**2
            spot = paint[sl]
            spot[(inside < 1.72) & (dy > 0)] *= .71
            mark = inside < 1
            spot[mark] = (1.-.16*dy[mark, None]/rad)*color
    for center, color in ((.062, (134, 49, 28)), (.155, (202, 139, 85))):
        dx, dy = (u-center)/.034, (v-.5)/.042
        bounds = (abs(dx) < 1.21) & (abs(dy) < 1.3)
        paint[bounds] = (1-.21*dy[bounds, None])*color
        paint[bounds & (dy < -.34) & (abs(dx) < .44) & (dy > -.46)] *= 1.35
    for _ in range(74):
        cx, cy = rng.integers(10, 502), rng.choice([27, 106, 131, 142, 155])+rng.normal(0, 4)
        sl = np.s_[int(cy)-8:int(cy)+9, cx-10:cx+11]
        chip = np.hypot(.45*(x[sl]-cx), y[sl]-cy) + rng.random((17, 21))*1.6
        radius = rng.uniform(1.1, 3.8)
        paint[sl][chip < radius+.96] = (119, 82, 55)
        paint[sl][chip < radius] = (50, 48, 43)
    rgba = np.full((512, 512, 4), 255, np.uint8)
    rgba[:, :, :3] = np.clip(paint * rng.normal(1., .033, (512, 512, 1)), 0, 255)
    return rgba


def build(work, game, bindir, env):
    cloth.build(work, game, bindir, env, MODEL, ENAMEL, mesh(), enamel(), surface="metal", mass=.5, hull=hull())
