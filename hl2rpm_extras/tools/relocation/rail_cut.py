"""The workers' road under the sorting tracks. Shared geometry on both sides of t12.

                       field -> road
      +--------+             +======>
      | track  |         +---+
      | fans   |         |
              +----X-----+
              |    ^ global survey point
          +---+
   =======+
   from the gas works

The two old loading tunnels are joined by the cross passage. In either
direction the turn hides the next exterior until after a normal free-walk
changelevel. The two triggers are deliberately on opposite sides of X.
"""
from __future__ import annotations

from math import sqrt

from architecture import CLIP, SKY, TRIGGER, Surface, fit, sides
from doorways import atlas
from foundry import path
from railway import BALLAST, CONC, GRANITE, IRON, STEEL, WARM, ZINC

BED = 96
CUT = 1024
SPRING = 152
HALF_WIDTH = 160
SHIFT = 672
PIER = "brick/brickwall037c"
WALL = "brick/brickwall031a"
DADO = "concrete/concretewall001a"
PAVING = "concrete/concretefloor015a"
ROOF = "concrete/concretefloor027a"
LINE = "metal/metalwall086a"


def survey(cell):
    edge = atlas()["links"]["t12"]
    if cell not in (edge["a"], edge["b"]):
        raise ValueError(f"No access from {cell} to the sorting tracks")
    side = -1 if cell == edge["a"] else 1
    x, y = edge["anchors"][cell]
    return x + side*CUT, y + side*SHIFT, BED


def vault(m, x, y, side):
    """Extrados and solid arch at the mouth of the tunnel."""
    def soffit(a):
        return round(sqrt(232**2 - a*a) - 16, 3)
    a, b = sorted((x, x-side*320))
    # Tops are on the underside of the horizontal bridge deck. End points
    # of the two centre pieces meet the tangent of the barrel.
    for left in range(-HALF_WIDTH, HALF_WIDTH, 20):
        right = left+20
        pts = [(y+left, BED+soffit(left)), (y+right, BED+soffit(right))]
        if right != 0:
            pts.append((y+right, BED+216))
        if left != 0:
            pts.append((y+left, BED+216))
        mats = [PIER] * len(pts)
        mats[1] = Surface(ROOF, .25, .25, align=True)
        m.detail.append(m.prism("yz", pts, a, b, PIER, 16, edge=mats))
    # Model -Y points outwards. Concrete collision remains in the vault.
    m.prop(path("skew_arch"), (x, y, BED), 90*side, solid=0)
    for over, z, height, depth, material in ((230, 259, 11, 14, GRANITE), (237, 270, 7, 21, CONC)):
        u, v = sorted((x, x+side*depth))
        m.trim((u, y-over, BED+z), (v, y+over, BED+z+height), material)
    m.finish()


def rail_cut(m, cell):
    edge = atlas()["links"]["t12"]
    ax, ay = edge["anchors"][cell]
    towards = 1 if cell == edge["a"] else -1
    other = edge["b"] if towards == 1 else edge["a"]
    x, y, _ = survey(cell)
    b, t = m.structural, m.trim

    def bounds(s, a, c, u, v, z, top):
        p = ax+s*a, ay+s*u, BED+z
        q = ax+s*c, ay+s*v, BED+top
        return tuple(map(min, p, q)), tuple(map(max, p, q))

    # Local UV phase across the seam, independent of the origin of each
    # map. The real anchors differ by 26,245 HU, not a texture repeat.
    def longitudinal(material, direction=1):
        return Surface(material, sx=(-4*direction*ax) % 512)

    b(*bounds(1, -CUT, CUT, -896, 896, -656, 0), sides(PIER, top=longitudinal(PAVING)), 32)
    b(*bounds(1, -CUT, CUT, -896, 896, 216, 382),
      sides(WALL, bottom=longitudinal(ROOF), top=BALLAST), 32)
    for s in (-1, 1):
        # One cheek carries the wall from the crotch of each pair of lanes.
        # The straight length is shared, with no solid crossing its width.
        for span in ((-CUT, 352, 112, 832), (-CUT, CUT, 832, 896),
                     (704, CUT, 112, 512), (704, CUT, -112, 112)):
            b(*bounds(s, *span, 0, 216), sides(PIER, north=longitudinal(PIER, -1),
                                                    south=longitudinal(PIER)))
        if s == towards:
            # The remote length is in solid fill. This face is beyond
            # both tangent sight lines through the central passage.
            b(*bounds(s, 704, CUT, 512, 832, 0, 216), PIER)
        # A raised cable chase follows both bends, clear of the wheel path.
        for span in ((-704, 352, 104, 112), (352, 360, 104, 824),
                     (352, 704, 824, 832), (696, 704, 104, 512)):
            t(*bounds(s, *span, 0, 25), DADO)
            t(*bounds(s, *span, 25, 29), GRANITE)
        # The two outlets are bolted to the same wall as the conduit.
        # Run from x=-668 to +316. The 31 HU cabinets swallow the ends.
        for dx in (-545, -299, -53, 193):
            m.prop(path("cable_chase"), (ax+s*dx, ay+s*112, BED+145),
                   0 if s > 0 else 180, solid=0)
        for dx in (-679, 327):
            m.prop("props_lab/powerbox01a", (ax+s*dx, ay+s*99.8, BED+143),
                   -90*s, solid=0)
        # Bolted corners, not a texture on the traffic surface.
        for dx, dy in ((353, 113), (703, 505)):
            t(*bounds(s, dx-3, dx+3, dy-6, dy+6, 29, 84), IRON)
            for h in (32, 49, 80):
                t(*bounds(s, dx-3.6, dx+3.6, dy-6.5, dy+6.5, h, h+2), LINE)
        # Read a single turn at a time. The two signs on each end
        # face opposite directions. The cross walls stay clear. Mount
        # the backs 0.75 HU off the brick on two galvanized straps.
        def marker(plane, mid, view, length):
            face = "east" if s*view > 0 else "west"
            panel = fit("city27/rail/bend_left", 512, 256)

            def frame(d0, d1, start, end, bottom, top):
                near, far = sorted((plane+view*d0, plane+view*d1))
                return bounds(s, near, far, start, end, bottom, top)

            low, high = 93-length/4, 93+length/4
            for offset in (-.395, .395):
                centre = mid+int(length*offset)
                t(*frame(0, .75, centre-2, centre+2, low-4, high+4), ZINC, 8)
            t(*frame(.75, 2, mid-length/2, mid+length/2, low, high),
              sides(IRON, **{face: panel}), 8)

        marker(352, 673, 1, 128)
        marker(704, 2, -1, 88)
        # Seepage above the loading tunnel, a belt of dirt below the
        # conduit and two different stains on the worn turning radius.
        for dx, dy, dz, mark in ((353, 419, 151, 11 if s > 0 else 12),
                                 (-212, 111, 77, 1 if s > 0 else 2),
                                 (703, 317, 149, 2 if s > 0 else 11),
                                 (462, 593, 1, 7 if s < 0 else 8),
                                 (601, 154, 1, 6 if s < 0 else 3)):
            m.entity("infodecal", (ax+s*dx, ay+s*dy, BED+dz),
                     texture=f"decals/decalstain{mark:03d}a")
        for dx in (-557, -205, 147):
            t(*bounds(s, dx, dx+52, 84, 89, 0, .75), LINE)
        m.finish()
        for dx, dy in ((279, 4), (525, 616)):
            sx, sy = ax+s*dx, ay+s*dy
            m.prop("props_c17/light_domelight02_on", (sx, sy, BED+216), 0, solid=0)
            m.lamp((sx, sy, BED+176), WARM, 172, 392)
    vault(m, x, y, -towards)
    mark = edge["landmark"]
    m.entity("info_landmark", (ax, ay, BED+16), targetname=mark)
    m.entity("trigger_transition", targetname=mark,
             children=[m.brush(*bounds(1, -208, 208, -112, 112, 0, 216), TRIGGER)])
    m.entity("trigger_changelevel", map=atlas()["cells"][other]["map"], landmark=mark,
             spawnflags=0, children=[m.brush(*bounds(towards, 76, 108, -112, 112, 0, 216), TRIGGER)])
    for dx, dy in ((916, SHIFT), (690, SHIFT), (517, 531), (516, 326),
                   (467, 80), (263, 0), (48, 0)):
        m.node(ax-towards*dx, ay-towards*dy, BED+5)
    m.entity("env_cubemap", (ax, ay, BED+66), cubemapsize=0)


def abutment(m, cell, ceiling):
    """Rail deck above the working cut, with the sealed ends in bank fill.

    In local coordinates u points into the filled embankment, v follows
    the track. The platform face is u=0 and the paving is at BED.
    """
    x, y, _ = survey(cell)
    side = 1 if cell == "industrial" else -1
    lower, upper = -1808, 2112
    b, t = m.structural, m.trim

    def at(u, v, z):
        return x+side*u, y+side*v, z

    def block(u, v, z, w, end, high, mat, *, structural=False, lm=24):
        p, q = at(u, v, z), at(w, end, high)
        (b if structural else t)(tuple(map(min, p, q)), tuple(map(max, p, q)), mat, lm)

    # Continue over both shoulders. Retain a narrow strip of track in
    # the sky volume so the wheel contact is visible from the high path.
    for start, end in ((lower, -224), (1568, upper)):
        block(0, start, -560, 368, end, 478, sides(PIER, top=BALLAST),
              structural=True, lm=32)
    block(0, lower, ceiling, 368, upper, ceiling+24, SKY, structural=True, lm=64)
    block(368, lower, 478, 392, upper, ceiling+24, SKY, structural=True, lm=64)
    block(0, lower-24, 478, 392, lower, ceiling+24, SKY, structural=True, lm=64)
    block(0, upper, 478, 392, upper+24, ceiling+24, SKY, structural=True, lm=64)
    # The short wing on the left turns into the bank. Stone courses below
    # the deck and stone coping to keep rain off the parapet.
    block(-25, lower, 467, 0, upper, 490, GRANITE)
    block(-31, lower, 483, -25, upper, 490, CONC)
    block(-14, lower, 490, 11, upper, 526, WALL)
    block(-18, lower, 526, 15, upper, 532, GRANITE)
    for v in (-1545, -1290, -1035, -780, -525, -270, 270, 525, 780, 1035, 1290, 1545, 1800):
        block(-18, v-18, -178, 0, v+18, 467, WALL)
        block(-33, v-24, -178, -18, v+24, BED+44, DADO)
        block(-27, v-24, 435, -18, v+24, 467, PIER)
        block(-24, v-21, 490, -14, v+21, 526, PIER)
        block(-24, v-21, 526, -18, v+21, 532, PIER)
        block(-24, v-21, 532, 15, v+21, 536, PIER)
        block(-26, v-23, 536, 17, v+23, 545, CONC)
    for z in (BED+34, BED+43):
        for start, end in ((lower, -237), (237, upper)):
            block(-6, start, z, 0, end, z+5, DADO)
    # The lights face down the track. One line of parked cars, no
    # simulation or collision on the far side of the retaining wall.
    for u in (94, 156):
        block(u-3, lower, 481, u+3, upper, 488, STEEL)
    for v in range(lower+8, upper-6, 28):
        block(76, v-4, 478, 174, v+4, 481, IRON)
    m.finish()
    post = "props_trainstation/"
    for model, pos in (("diesel", -883), ("boxcar2", -346), ("boxcar", 94),
                       ("boxcar2a", 534), ("boxcar2", 974)):
        m.prop(post+model, at(125, pos, 490), 90*side, solid=0)
    for v in (-106, 1246):
        m.prop(post+"light_signal001b", at(39, v, 574), -90*side, solid=0)
    # Four old timber poles support the line from the signal cabin.
    for i, v in enumerate((-1488, -314, 942, 1897)):
        m.prop("props_c17/utilitypole03a", at(265, v, 476), 90*side, solid=0)
        for j, u in enumerate((209, 321)):
            key = f"sc_signal_{j}_"
            m.entity("move_rope" if i < 3 else "keyframe_rope", at(u, v, 913),
                     targetname=key+str(i), NextKey=key+str(i+1) if i < 3 else "",
                     Slack=19, Type=0, Subdiv=3, RopeMaterial="cable/cable", Width=1.65,
                     TextureScale=1, Collide=0)
    # Iron collision stops the player climbing into the unbuilt yard.
    block(-4, lower, 532, 0, upper, ceiling, CLIP)
    m.finish()
    return tuple(sorted((y+side*lower, y+side*upper)))
