"""Platform parcel scale, with the tare and receipt in one texture.

Local front faces -Y. One drawing unit equals one Hammer unit. The
handwheel and the tear-off book are on opposite sides of the pillar.
"""
from math import cos, radians, sin

from station_iron import X, Y, Z, EDGE, IRON, TIN, WOOD, circle, clip_rect


def claim_tag(m):
    """Counterfoil tied around the worn grip of suitcase001a.

    The origin and orientation are the case's. Its top skin is +7.89
    and the moulded handle peaks at +9.36. The tag folds over the short
    end visible from the platform. Include the missing leather wrap.
    """
    q = m.lod
    m.section("belt repair")
    m.round((-2.85, .61, 9.04), (3.44, .61, 9.04), .79, Y, WOOD, 12)
    if not q:
        for x in (-2.52, 3.07):
            m.round((x, .61, 9.04), (x+.16, .61, 9.04), .85, Y, TIN, 9)
        # One turn has come loose along the back of the grip.
        m.beam((.33, 1.22, 9.14), (.28, 2.43, 8.05), 1.96, .27, X, WOOD, .06)

    m.section("punched counterfoil")
    # Unroll the stock receipt. The claim number runs over the lip,
    # facing the reader. The office stamp stays on the weighing book.
    rows = [(-6.09, 8.17, 2.95, .054), (-8.21, 8.09, 4.68, .108),
            (-14.86, 8.08, 4.68, .237), (-15.78, 7.89, 4.68, .246),
            (-16.16, 7.34, 4.68, .259), (-16.55, 4.71, 4.68, .455),
            (-16.81, 2.71, 4.68, .579)]
    if q == 2:
        rows = [rows[i] for i in (0, 1, 2, 4, 5, 6)]
    first = len(m.charts)
    rings = []
    for i, (x, z, w, _) in enumerate(rows):
        p = rows[max(0, i-1)]
        r = rows[min(i+1, len(rows)-1)]
        norm = (X*(r[1]-p[1])-Z*(r[0]-p[0])).normalized()
        rings.append([X*x+Y*(u+.14)+Z*z-norm*v for u, v in clip_rect(2*w, .116)])
    m.skin(rings, "newsprint")
    for i, (_, _, _, t) in enumerate(rows[:-1]):
        v = rows[i+1][3]
        if i == 1:
            # 72 x 51 texels on 9.36 x 6.65 units. Stretching the thin
            # heading of the receipt across the lid deforms the letters.
            chart = [(u/1024, y/512) for u, y in ((86, 11), (14, 11), (14, 62), (86, 62))]
        else:
            chart = [(.95, t), (.55, t), (.55, v), (.95, v)]
        m.charts[first+4*i] = ("weighbill", chart)
    if q < 2:
        m.round((-7.4, .48, 8.1), (-7.4, .48, 8.28), .51, X, TIN)
        m.sweep([(-7.4, .48, 8.25), (-4.46, .41, 8.66), (-3.24, -.17, 8.86),
                 (-3.26, .56, 9.59), (-3.28, 1.41, 8.87), (-4.46, 1.16, 8.55),
                 (-7.34, .86, 8.03)], circle(.09, 6 if not q else 4), Z, EDGE)


def parcel_scale(m):
    q = m.lod
    # Low platform plus a narrow upright. A third hull for the dial keeps
    # the base step climbable without a full-height invisible wall.
    if q == 3:
        m.box((0, -3, 3.5), (44, 47, 7))
        m.box((0, 13, 30), (17, 13, 46))
        m.round((0, 5, 68), (0, 20, 68), 14.6, X)
        return

    n = (32, 20, 12)[q]
    m.section("levelling feet")
    if q < 2:
        for u in (-17.4, 17.4):
            for v in (-22, 15):
                m.turn((u, v, 0), ((-.22, 2.58), (.62, 2.58), (1.17, 1.4),
                                    (2.4, 1.4)), IRON, 10 if not q else 6)
    m.box((0, -3.5, 2.87 if q < 2 else 1.7),
          (42.6, 44.8, 2.76 if q < 2 else 3.75), EDGE, 1.06)
    m.section("weighing bed")
    m.box((0, -10.5, 5.35), (44.1, 32.73, 2.68), IRON, 1.25)
    if q == 2:
        m.box((0, -10.5, 7.01), (43., 31., .91), WOOD)
    else:
        for j in range(6):
            y = -23.5+5.18*j
            m.beam((-21.65, y, 6.96), (21.65, y, 6.96), 5.07, .97, Y, WOOD, .2)
            if not q:
                for sign in (-1, 1):
                    x = sign*18.7
                    m.round((x, y, 7.4), (x, y, 7.53), .34, X, TIN, 7)
        for s in (-1, 1):
            m.beam((s*21.94, -26.54, 6.84), (s*21.94, 5.54, 6.84),
                   .63, 1.05, X, TIN, .25)

    m.section("tapered enamel standard")
    foot = [(3.8, 19.5, 12.6), (6.45, 19.5, 12.6), (7.28, 17.5, 10.9),
            (9.16, 17.5, 10.9), (11.4, 13.2, 9.4), (51., 10.4, 8.6),
            (53., 14.1, 10), (57.6, 14.1, 10)]
    if q:
        foot = [foot[i] for i in (0, 1, 4, 5, 7)]
    m.skin([[X*x+Y*(13+y)+Z*z for x, y in clip_rect(w, d, 1.64 if q < 2 else 0)]
            for z, w, d in foot], EDGE)
    if q < 2:
        for u in (-2.55, 0, 2.55):
            m.round((u, 8.38, 12.2), (u, 8.69, 48.), .39, X, IRON)
        # Zero adjuster on the left, knurl outside the coloured housing.
        m.round((-8.73, 13, 35), (-4.76, 13, 35), 1.3, Y, TIN)
        m.turn((-8.55, 13, 35), ((-.73, 2.43), (.53, 2.43), (1.1, 1.6)), IRON,
               14 if not q else 8, axes=(Y, Z, X))

    m.section("drum")
    pivot = (0, 13, 68)
    axes = (X, Z, -Y)
    body = [(-6.08, 8), (-5.8, 10), (-3.87, 14.25), (-3.33, 14.87),
            (4.1, 14.87), (4.64, 14.6), (5.5, 13.6)]
    m.turn(pivot, body if q < 2 else [body[i] for i in (0, 2, 6)], EDGE, n, axes=axes)
    if q != 2:
        m.hoop((0, 7.33, 68), 13.89, 1.29, Y, TIN, n, depth=1.27)
    m.turn(pivot, ((5.38, 13.27), (5.8, 13.27)), IRON, n, axes=axes)
    # Work.skin ends on the front cap, winding from +X towards +Z.
    m.charts[-1] = ("weighbill", [(.25+u*.247, .5-v*.494) for u, v in circle(1, n)])
    if q < 2:
        m.round((0, 7.24, 68), (0, 6.51, 68), 1.27, X, TIN, 12)
        if not q:
            for x, z in circle(13.85, 6):
                m.round((x, 6.83, 68+z), (x, 6.48, 68+z), .3, Z, IRON, 6)

    m.section("carbon book")
    # A shallow sloping desk tips the document towards the reader. Two
    # separate brass ears meet the outer edge of the paper, above the type.
    a = radians(27)
    rise, front = Z*cos(a)+Y*sin(a), -Y*cos(a)+Z*sin(a)
    centre = Y*1.6+Z*42.4
    def pt(x, v, h=0):
        return centre + X*x + rise*v + front*h
    if q < 2:
        for s in (-1, 1):
            m.beam((s*4, 9.7, 27), pt(s*5, -7.44, -.15), 1.33, 1.64, X, EDGE, .31)
            m.beam((s*4, 9.55, 48), pt(s*5, 7, -.13), 1.33, 1.53, X, EDGE, .31)
    m.beam(pt(0, -10), pt(0, 10), 17.25, 1.45, X, WOOD, .41)
    m.beam(pt(-8.5, -9.63, 1.27), pt(8.5, -9.63, 1.27), 1.02, 1.23, rise, IRON, .2)
    # The top sheet occupies x=552..983 in the right half of the atlas.
    corners = clip_rect(14.92, 17.14)
    m.skin([[pt(x, v, h) for x, v in corners] for h in (.63, 1.15)], "newsprint")
    m.charts[-1] = ("weighbill", [(.54, .971), (.96, .971), (.96, .029), (.54, .029)])
    if q < 2:
        m.beam(pt(-3.38, 8.5, 1.24), pt(3.38, 8.5, 1.24),
               1.54, .51, rise, TIN, .15)
        m.round(pt(-2.86, 8.86, 1.55), pt(2.86, 8.86, 1.55), .47, rise, IRON, 6)
        if not q:
            for x in (-2.51, 2.51):
                m.beam(pt(x, 8.48, 1.43), pt(x, 7.72, 1.23), .43, .27, X, EDGE)
