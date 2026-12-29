"""On the former canal towpath the tram company raised a converter station.

A service lorry still fits the low arch. The inner door sits beside the
shutters, set back far enough to hide a map transition around the bend.
The bell on the street side picked up calls from the overhead line crew.
"""
from architecture import CLIP, ND, Surface, fit, sides
from doorways import portal
from facades import COPPER, PITCH, Elevation
from hall import head, segment
from railway import (ASHLAR, BASE, BRICK, CONC, CORNICE, GRANITE, IRON, LIME,
                     NAVY, PUBLIC, RUBBLE, STEEL, STONE, TIMBER, WARM, ZINC)

CITY = "props_c17/"
ARCH = -1718
DOOR = -2154
RUST = "brick/brickwall014a"
AIR = "brick/brickwall014b"
SHUTTER = "metal/metaldoor032a"


def converter_lane(m, lane, walk):
    """Two occupied stairwells face the cart entrance to the converter."""
    left = Elevation(m, (-270, ARCH, walk), "east")
    right = Elevation(m, (270, -1536, walk), "west")
    left.stair_return(-1560-ARCH, 5, "limestone", depth=416)
    right.stair_return(-1536-ARCH, 5, "ministry", depth=511, blind=True)
    # The van lane is six units below the pavements. Bring both
    # stone bases down to the road where the kerbs stop.
    t = m.trim
    t((-270, ARCH, lane), (-260, -1560, walk), GRANITE)
    t((260, ARCH, lane), (270, -1536, walk), GRANITE)
    # The feed crosses above the arch. The meter cabinet sits below
    # the support, with the service conduit carried under the sill.
    t((261, -1680, -12), (270, -1567, 91), RUST)
    t((254, -1683, 86), (270, -1564, 93), STONE)
    t((251, -1686, 93), (270, -1562, 96), ZINC)
    m.prop("props_lab/powerbox01a", (249, -1597, 34), 180)
    m.prop("props_lab/powerbox02b", (255, -1651, 21), 180)
    t((250, -1599, 56), (254, -1595, 79), IRON)
    t((250, -1652, 75), (254, -1598, 79), IRON)
    t((250, -1653, 32), (254, -1649, 76), IRON)
    for y in (-1638, -1612):
        t((248, y-2, 73), (261, y+2, 81), STEEL)
    for y in (-1597, -1651):
        t((249, y-3, lane), (255, y+3, 12), IRON)
    # The bracket has two feet separated vertically. Back them with a
    # pier so the masonry, rather than the stair glass, takes the load.
    t((264, -1556, 228), (270, -1540, 284), ASHLAR)
    m.prop(CITY+"utilitypolemount01a", (228, -1548, 267), 90, solid=0)
    m.finish()


def feed_wires(m, pin):
    """Ceramic tips on the roof and the three actual pins of the wall stay."""
    for i, (x, tip) in enumerate(((-40, 216.3), (0, 229.7), (40, 243.2))):
        a, b = f"sq_plant_{i}", f"sq_stay_{i}"
        m.prop(CITY+"utilityconnecter006d", (x, -1903, 571), solid=0)
        pin((x, -1903, 595), a, b, 4)
        pin((tip, -1548, 298), b, "sq_traction" if i == 0 else "", 2)
    # The outermost pin clears the cornice as the feeder turns out
    # to the steel shoe of the existing tram span.
    pin((413, -1417, 231), "sq_traction", "")


def substation(m, lane, walk):
    converter_lane(m, lane, walk)
    b, t = m.structural, m.trim
    # Two course stone springers. Only the flat slab and jambs are world
    # brushes. The sloping course inside the arch is outside VIS.
    b((-246, -2160, 168), (246, ARCH, 346), RUST, 32)
    for x in (-1, 1):
        lo, hi = sorted((180*x, 282*x))
        b((lo, DOOR, lane), (hi, ARCH, 168), BRICK)
        t((lo-6, ARCH, lane), (hi+6, ARCH+9, 18), RUBBLE)
        t((lo-11, ARCH-4, 16), (hi+11, ARCH+16, 26), STONE)
        t((lo-4, ARCH, 28), (hi+4, ARCH+7, 66), ASHLAR)
        t((lo-9, ARCH, 66), (hi+9, ARCH+16, 78), CORNICE)
        lo, hi = sorted((152*x, 180*x))
        b((lo, -2156, lane), (hi, ARCH, walk+2), GRANITE)
    head(m, 0, ARCH, 180, -1, base=78, rise=66, width=18, outside=True, body=RUST)
    for i in range(12):
        p, q = (segment(0, 78, 180, 66, j, 12) for j in (i, i+1))
        m.detail.append(m.prism("xz", (p, q, (q[0], 168), (p[0], 168)),
                                -2155, ARCH-22, CONC, 24))
    t((-184, ARCH-22, 166), (184, ARCH, 169), RUST)
    t((-251, ARCH-6, 168), (251, ARCH+11, 178), CORNICE)
    t((-254, ARCH-6, 178), (254, ARCH+16, 185), STONE)
    m.finish()
    # The end of this cell. A smaller, inset pedestrian exit and a closed
    # industrial roller shutter have distinct silhouettes.
    b((-262, -2212, lane), (268, DOOR-10, 177), BRICK)
    t((-178, DOOR-10, lane), (52, DOOR+6, 107), sides(IRON, north=fit(SHUTTER, 512, 512)))
    t((-182, DOOR-10, 107), (56, DOOR+18, 130), IRON)
    t((-178, DOOR+5, lane), (52, DOOR+10, lane+7), ZINC)
    t((52, DOOR-10, lane), (78, DOOR+12, 122), BASE)
    t((146, DOOR-10, lane), (180, DOOR+12, 122), BASE)
    t((78, DOOR-10, 63), (146, DOOR-7, 122), BASE)
    portal(m, "square", "towpath", "north", label="canal", narrow=True, distance=126)
    m.prop(CITY+"light_cagelight01_on", (112, DOOR+16, 99), 90, solid=0)
    m.lamp((113, DOOR+49, 79), WARM, 74, 218)
    m.prop(CITY+"light_industrialbell01_on", (0, -1893, 143), solid=0)
    m.lamp((-13, -1892, 93), PUBLIC, 108, 244)
    m.finish()
    upper = Elevation(m, (0, ARCH, 0), "north")
    d = upper.band
    d(-246, 246, -2, 5, 185, 326, RUST)
    for u in (-231, -83, 83, 231):
        d(u-11, u+11, 0, 13, 185, 333, BRICK)
        d(u-16, u+16, 0, 18, 304, 319, CORNICE)
    for x in (-157, 0, 157):
        d(x-58, x+58, 5, 9, 193, 313, upper.front(fit(AIR)))
        d(x-49, x+49, 9, 17, 215, 220, LIME)
        for offset in (-31, 31):
            d(x+offset-2, x+offset+2, 9, 12, 220, 284, STEEL)
    for y, z, level in ((15, 318, 324), (23, 324, 335), (28, 337, 344)):
        d(-251, 251, -4, y, z, level, CORNICE if y == 15 else STONE)
    upper.pitch(-257, 257, -447, 26, 346, 113, 162, COPPER, end=120)
    for x in (-200, 200):
        upper.pipes(x, 324)
    # An iron gantry with two lightning arrestors spans the service roof.
    for x in (-83, 83):
        t((x-5, -1908, 436), (x+5, -1898, 556), IRON)
        for dz in (494, 539):
            t((x-21, -1914, dz), (x+21, -1892, dz+9), STEEL)
        t((x-2, -1905, 546), (x+2, -1901, 611), IRON)
    for a, c in ((-82, -2), (-2, 82)):
        m.girder("xz", (a, 491), (c, 539), -1907, -1899, 5, STEEL)
        m.girder("xz", (a, 539), (c, 491), -1907, -1899, 5, STEEL)
    for z in (489, 538):
        t((-87, -1908, z), (87, -1898, z+8), STEEL)
    m.finish()
