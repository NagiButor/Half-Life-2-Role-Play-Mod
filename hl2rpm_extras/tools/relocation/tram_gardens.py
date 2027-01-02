"""Tram gardens at the two edges of Western Station Square.

The former gardens remain outside the clear axis from the zebra to
allocation. The western bed backs the newspaper queue. The eastern one
runs along the houses, stopping short of the maintenance lane and the
street crossing. Keep their crowns in the view from the booking hall.
"""
from math import atan2, degrees, dist
import cab_post

from architecture import Surface
from foundry import path as casting
from railway import ASHLAR, GRANITE

CIVIC = "props_trainstation/"
TREE = "props_foliage/tree_deciduous_"
PAPER = cab_post.CENTRE
WESTERN = (-444, -665)
GARDENS = (WESTERN, (1376, -548))
# The rail segments have two posts of their own, just over 64 units
# between the outsides of the finials. A diagonal takes up 45.5 per axis.
RUN = 64.5
LOAM = Surface("nature/dirtfloor009c", .22, .22)
CROWNS = ((-496, -654, "01a", 21), (-358, -668, "03b", 121),
          (1387, -515, "01a", 182), (1368, -640, "03a", 157))
SEATS = ((-411, -776, -90), (1264, -556, 180))


def perimeter(centre, inset):
    """Coping mitres land on the same half-unit grid as the rail feet."""
    h = RUN/2
    a = h*3
    b, c = a+45.5, h+45.5
    a, b = a-round(inset*.4142), b-inset
    h, c = h-round(inset*.4142), c-inset
    pts = ((-a, -c), (a, -c), (b, -h), (b, h),
           (a, c), (-a, c), (-b, h), (-b, -h))
    x, y = centre
    if centre == WESTERN:
        return [(x+u, y+v) for u, v in pts]
    return [(x-v, y+u) for u, v in pts]


def pairs(points):
    return zip(points, points[1:]+points[:1])


def ironwork(centre):
    for p, q in pairs(perimeter(centre, 0)):
        count = round(dist(p, q)/RUN)
        dx, dy = [(v-u)/count for u, v in zip(p, q)]
        for j in range(count):
            yield p[0]+(j+.5)*dx, p[1]+(j+.5)*dy, degrees(atan2(dy, dx))-90


def silhouettes(m, level, offset=0, *, distant=False):
    m.prop(casting("cab_column"), (PAPER[0], PAPER[1]+offset, level), cab_post.YAW,
           solid=0 if distant else 6)
    if not distant:
        cab_post.front(m, level, offset)
    for x, y, form, angle in CROWNS:
        # Root flares sit below the soil. The low detail proxy already
        # provided by the game is enough for the first view through glass.
        if distant and form == "03b":
            continue
        suffix = "-lod" if distant and form == "01a" else ""
        m.prop(TREE+form+suffix, (x, y+offset, level+10.5), angle,
               solid=0 if distant else 6)


def gardens(m, level):
    silhouettes(m, level)
    for site in GARDENS:
        def bed(outline, low, high, material):
            m.detail.append(m.prism("xy", outline, level+low, level+high, material))
        bed(perimeter(site, -4), 0, 8, GRANITE)
        earth = perimeter(site, 7)
        bed(earth, 8, 11, LOAM)
        # Build the coping as a ring, not a slab over the soil.
        for (a, b), (c, d) in zip(pairs(perimeter(site, -6)), pairs(earth)):
            bed([a, b, d, c], 8, 14, ASHLAR)
        # Use one low clip ring around each bed. Projectiles pass between the bars.
        for (a, b), (c, d) in zip(pairs(perimeter(site, -2)), pairs(perimeter(site, 2))):
            bed([a, b, d, c], 14, 51, "tools/toolsclip")
        for x, y, yaw in ironwork(site):
            m.prop(CIVIC+"handrail_64decoration001a", (x, y, level+32.75), yaw,
                   solid=0, fademindist=1312, fademaxdist=1970)
        m.finish()
    for x, y, yaw in SEATS:
        m.prop(CIVIC+"benchoutdoor01a", (x, y, level+11.35), yaw)
    # The municipal bins sit at the ends of the seats, on the approach
    # side and away from the station's crossing and the central queue.
    for x, y, yaw in ((-327, -768, -90), (1269, -473, 180)):
        m.prop(CIVIC+"trashcan_indoor001b", (x, y, level+20), yaw)
