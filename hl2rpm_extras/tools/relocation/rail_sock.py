"""Cut a small story prop for the kiosk rail. All dimensions in Hammer units.

The sock is one continuous squashed tube. Its elastic is rolled across a
3.5 unit bar and caught under the front fold. The knit, two indigo bands
and darker, mended toe use a single small diffuse texture.
"""
from __future__ import annotations

from pathlib import Path
import struct
import subprocess

import numpy as np

from signshop import write_vtf


MODEL = "models/city27/rail_sock"
FABRIC = "materials/models/city27/stocking"
MODEL_FILES = (".mdl", ".vvd", ".dx90.vtx")
FILES = [MODEL+s for s in MODEL_FILES] + [FABRIC+s for s in (".vtf", ".vmt")]


def knit():
    """Fade the two stripes at the stretched ridges."""
    y, x = np.mgrid[0:256, 0:128]
    u, v = x / 128, y / 256
    rng = np.random.default_rng(35827)
    ridge = np.sin(np.pi*2*(u*20+.09*np.cos(v*151)))**2
    chevron = np.cos(np.pi*2*(v*44+.36*np.abs(np.sin(np.pi*u*40))))
    shade = (1 + .023*chevron - .106*ridge + rng.normal(0, .037, u.shape))
    shade *= .99 - .04*np.cos(31.42*u+6*v) + .035*np.sin(68*v+11*u)
    fabric = np.broadcast_to([232., 224., 202.], (*x.shape, 3)).copy()
    edge = v + .002*chevron
    bands = ((edge >= .286) & (edge < .308)) | ((edge >= .326) & (edge < .341))
    fabric[bands] = (63, 85, 94)
    fabric[edge > .945] = (173, 168, 149)
    rgba = np.full((*u.shape, 4), 255, np.uint8)
    rgba[:, :, :3] = np.clip(fabric * shade[:, :, None], 0, 255)
    return rgba


# Left and right extents, depth from rail, height, half thickness,
# slope across the ankle, and distance along the weave. The loop starts
# on the back of the rail and curls up and over its top edge.
PATTERN = (
    (-1.34, 1.70, -2.24, -2.67, .07, -.34, .010),
    (-1.48, 1.86, -2.43, -2.47, .28, -.32, .022),
    (-1.61, 1.85, -2.29, -1.44, .37, -.17, .059),
    (-1.62, 1.75, -2.24,  1.35, .31, .02, .119),
    (-1.59, 1.68, -2.09,  2.08, .31, .03, .149),
    (-1.57, 1.62, -1.32,  2.28, .38, .03, .169),
    (-1.51, 1.54,  1.44,  2.25, .36, .03, .210),
    (-1.46, 1.41,  2.07,  2.04, .27, .02, .228),
    (-1.41, 1.40,  2.25,  1.55, .31, .02, .246),
    (-1.68, 1.59,  2.38,   .72, .50, .12, .264),
    (-1.77, 1.66,  2.41,  -.47, .52, .14, .316),
    (-1.64, 1.55,  2.26, -1.60, .41, .23, .36),
    (-1.19,  .99,  2.18, -2.44, .44, .31, .384),
    (-1.61, 1.48,  2.39, -2.88, .72, .29, .406),
    (-1.94, 1.60,  2.48, -3.44, .93, .19, .434),
    (-1.43, 1.39,  2.45, -4.02, .62, .21, .459),
    (-2.31, 2.11,  2.55, -4.75, .68, .22, .498),
    (-2.18, 2.22,  2.62, -5.18, .53, .16, .513),
    (-2.29, 2.29,  2.55, -6.67, .69, .21, .558),
    (-2.61, 2.20,  2.64, -9.85, .54, .47, .664),
    (-2.55, 1.94,  2.73,-10.87, .67, .61, .697),
    (-2.92, 2.03,  2.78,-11.40, .51, .59, .717),
    (-3.35, 2.13,  2.78,-12.13, .77, .56, .746),
    (-4.76, 2.49,  2.86,-13.18, .88, .78, .794),
    (-6.52, 2.27,  2.97,-14.31, .93, 1.03, .846),
    (-7.68,  .99,  3.08,-15.27, .84, 1.24, .895),
    (-7.81,-1.84,  3.16,-16.08, .69,  .93, .929),
    (-7.38,-3.70,  3.20,-16.78, .56,  .48, .951),
    (-6.76,-4.86,  3.21,-17.23, .35,  .14, .972),
    (-6.13,-5.57,  3.22,-17.43, .13,  .05, .983),
)


def mesh(sides=16):
    vertices, uv, tris = [], [], []
    prev = None
    for i, (left, right, y, z, depth, roll, t) in enumerate(PATTERN):
        cy, cz = PATTERN[max(0, i-1)][2:4]
        ny, nz = PATTERN[min(i+1, len(PATTERN)-1)][2:4]
        dy, dz = ny-cy, nz-cz
        length = np.hypot(dy, dz)
        start = len(vertices)
        for j in range(sides+1):
            u = j/sides
            theta = u*np.pi*2
            c, s = np.cos(theta), np.sin(theta)
            # Ridge and two valleys continue across the knot and open out
            # over the ankle. Keep the underside of the cuff clear of steel.
            fold = .115*np.sin(4*theta + 9*t) + .14*np.sin(6*theta - 4*t)
            d = s*depth*(1+fold)
            h = .5*(right-left)
            # Twist the forefoot about the line of the seam, draw the
            # ankle off centre and let its weight pull the toe down.
            sag = max(0., (t-.74)/.26)
            curve = max(0., (t-.48)/.52)
            x = left+h*(1+c) + 1.9*np.sin(3.75*curve) + 1.3*sag
            across = y-d*dz/length - .8*sag*c + .52*curve*np.sin(theta*2.+i*.29)
            vertices.append((x, across, z+d*dy/length+c*roll+.26*curve*(c-.7)))
            uv.append((u, t))
            if prev is not None and j < sides:
                a, b = prev+j, start+j
                tris += [(a, b, a+1), (a+1, b, b+1)]
        prev = start
    for i, sign in ((0, -1), (len(PATTERN)-1, 1)):
        start = (sides+1)*i
        center = len(vertices)
        vertices.append(np.mean(vertices[start:start+sides], axis=0))
        uv.append((.5, PATTERN[i][-1]+.007*sign))
        for j in range(start, start+sides):
            tris.append((j, j+1, center) if sign < 0 else (j+1, j, center))

    p = np.asarray(vertices)
    n = np.zeros_like(p)
    idx = np.asarray(tris)
    a, b, c = p[idx].transpose(1, 0, 2)
    normals = np.cross(b-a, c-a)
    if np.any(np.linalg.norm(normals, axis=1) <= 1e-5):
        raise ValueError("Flat triangle in the pattern")
    for j in range(3):
        np.add.at(n, idx[:, j], normals)
    for start in range(0, (sides+1)*len(PATTERN), sides+1):
        n[start] = n[start+sides] = n[start]+n[start+sides]
    n /= np.linalg.norm(n, axis=1)[:, None]
    if not np.all(np.isfinite(n)):
        raise ValueError("Inverted fold in the pattern")
    return p, n, np.array(uv), idx


def cut(work):
    work.mkdir(parents=True, exist_ok=True)
    rest = 'version 1\nnodes\n0 "root" -1\nend\nskeleton\ntime 0\n0 0 0 0 0 0 0\nend\n'
    p, n, uv, tris = mesh()
    with (work / "rail_sock.smd").open("w", encoding="ascii", newline="\n") as out:
        out.write(rest+"triangles\n")
        for tri in tris:
            out.write("stocking\n")
            for i in reversed(tri):
                out.write("0 %.5f %.5f %.5f %.5f %.5f %.5f %.5f %.5f\n" %
                          (*p[i], *n[i], uv[i, 0], 1-uv[i, 1]))
        out.write("end\n")
    (work / "still.smd").write_text(rest, encoding="ascii")
    qc = work / "rail_sock.qc"
    qc.write_text('''$modelname "city27/rail_sock.mdl"
$staticprop
$origin 0 0 0 -90
$body "cloth" "rail_sock.smd"
$surfaceprop "cloth"
$cdmaterials "models/city27"
$sequence "idle" "still.smd" fps 1
''', encoding="ascii")
    return qc


def build(work, game, bindir, env):
    qc = cut(work)
    fabric = game / FABRIC
    fabric.parent.mkdir(parents=True, exist_ok=True)
    write_vtf(str(fabric.with_suffix(".vtf")), knit(), 0x10, False)
    fabric.with_suffix(".vmt").write_text('''"VertexLitGeneric"
{
    "$basetexture" "models/city27/stocking"
    "$surfaceprop" "cloth"
}
''', encoding="ascii")
    cmd = [str(bindir / "studiomdl.exe"), "-game", str(game), "-nop4", str(qc.resolve())]
    log = qc.with_suffix(".log")
    with log.open("wb") as out:
        status = subprocess.run(cmd, env=env, cwd=work, stdout=out, stderr=subprocess.STDOUT)
    if status.returncode or not all((game / i).is_file() for i in FILES):
        raise RuntimeError(log.read_text(errors="replace")[-1600:])
    # Check that all three compiled pieces belong to this mesh.
    sums = []
    for suffix, offset in zip(MODEL_FILES, (8, 8, 16)):
        with (game / (MODEL+suffix)).open("rb") as src:
            src.seek(offset)
            sums.append(struct.unpack("<I", src.read(4))[0])
    if len(set(sums)) != 1:
        raise RuntimeError(f"StudioMDL mismatch {sums} in {work}")
