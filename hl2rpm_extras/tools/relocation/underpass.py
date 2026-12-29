"""The two courts below the Terez viaduct.

The approach was here before the motorway deck. Two low pedestrian
passages survive underneath it. On the west side the old cable shop has
a failed street switch and a hand release inside the room. The much
narrower east alley backs onto a working substation.

Keep the underside at 202, aligned with the deck in square.bridge().
The two abutments remain world solids, including the occupied store.
"""
from __future__ import annotations

from architecture import fit, sides
from facades import Elevation
from forecourt import WALK, WEST, EAST
from foundry import path as casting
from hall import segment
from railway import (ASHLAR, BASE, BRICK, CEILING, CONC, GRANITE, IRON, NAVY,
                     PUBLIC, RUBBLE, STEEL, STONE, WARM, ZINC)

OUTER = 484
INNER = 436
BOW = 1760
WINCH = 2112
SHUTTER = "sq_winding"
INSIDE = "sq_pull"
OUTSIDE = "sq_fuse"
LEAF = "metal/metaldoor032c"
CITY = "props_c17/"


def interval(sign, u, v):
    return (u, v) if sign > 0 else (-v, -u)


def mouth(m, sign):
    """An open view of the fork under the bridge from the office door."""
    x = sign*BOW
    t = m.trim
    spring = WALK+130
    rim = [segment(x, spring, 82, 48, i, 12) for i in range(13)]
    for a, c in zip(rim, rim[1:]):
        m.detail.append(m.prism("xz", [a, c, (c[0], WALK+196), (a[0], WALK+196)],
                                INNER, OUTER, BRICK, 16))
    m.structural((x-82, INNER, WALK+196), (x+82, OUTER, 202), BRICK)
    m.prop(casting("viaduct_bow"), (x, OUTER, WALK), 180, solid=0)
    for side in (-1, 1):
        a, c = interval(side, 82, 105)
        t((x+a, OUTER, WALK), (x+c, OUTER+12, spring), "tools/toolsclip")
        # The rubbing strips protect the two inside corners. Don't run
        # them all the way to the cast face or into the player clip.
        a, c = interval(side, 80, 86)
        t((x+a, INNER-5, WALK), (x+c, INNER, WALK+82), IRON)

    m.finish()


def return_wall(m, sign):
    """The pavement stops against the old headwall and its storm drain."""
    x = sign*2224
    end = 772 if sign < 0 else 656
    a, c = interval(sign, 2224, 2400)
    b, t = m.structural, m.trim
    b((a, -1664, WALK), (c, 76, 301), BRICK, 32)
    t((max(WEST, a-5), -1668, 301), (min(EAST, c+5), 80, 320), ASHLAR)
    # Close the end of the viaduct even from eye level *inside* the
    # service bay. The older construction left 24 units open to sky.
    b((a, 76, WALK), (c, INNER, 202), BRICK, 32)
    b((a, INNER, WALK), (c, 1242, 301), BRICK, 32)
    t((max(WEST, a-5), INNER, 301), (min(EAST, c+5), 1246, 320), ASHLAR)
    a, c = interval(sign, 2215, 2224)
    t((a, OUTER, WALK), (c, end, WALK+14), RUBBLE)
    a, c = interval(sign, 2212, 2224)
    t((a, OUTER, WALK+14), (c, end, WALK+18), STONE)
    a, c = interval(sign, 2213, 2224)
    t((a, OUTER, 165), (c, end, 177), ASHLAR)
    side = Elevation(m, (x, OUTER, WALK), "east" if sign < 0 else "west")
    # Terminate a round shoe over the stone pavement below the flashing.
    side.rainwater(-sign*(end-OUTER-58), 209)
    m.prop(casting("bridge_vent"), (x, OUTER+68, WALK), 90 if sign < 0 else -90, solid=0)
    m.finish()


def abutment(m, sign):
    return_wall(m, sign)
    b, t = m.structural, m.trim
    for left, right in ((1640, BOW-82), (BOW+82, WINCH-52), (WINCH+52, 2224)):
        a, c = interval(sign, left, right)
        b((a, INNER, WALK), (c, OUTER, 202), BRICK)
        # Rustication follows the building's original roof spring.
        lo = left+24 if left == BOW+82 else left
        hi = right-24 if right == BOW-82 else right
        a, c = interval(sign, lo, hi)
        t((a, OUTER, WALK), (c, OUTER+7, WALK+14), RUBBLE)
        t((a, OUTER, WALK+14), (c, OUTER+10, WALK+18), ASHLAR)
    # A through cap ties the new concrete deck to the retained ironwork.
    a, c = interval(sign, 1640, 2224)
    t((a, OUTER, WALK+208), (c, OUTER+16, WALK+222), BASE)
    t((a, OUTER, WALK+222), (c, OUTER+19, WALK+227), GRANITE)
    t((a, INNER, 202), (c, OUTER+15, 216), sides(CONC, top=ZINC))
    for u in (1918, 1995):
        m.prop(casting("bridge_vent"), (sign*u, OUTER, WALK), 180, solid=0)
    # Repair straps and the cast overhangs follow the bearing centres.
    for u in (1650, 1877, 2054, 2182):
        a, c = interval(sign, u-5, u+5)
        t((a, OUTER, WALK+171), (c, OUTER+8, WALK+208), IRON)
        m.girder("yz", (OUTER+6, WALK+184), (OUTER+23, WALK+208),
                 a+1, c-1, 5, STEEL)
    m.finish()
    mouth(m, sign)


def rolling_gate(m, sign):
    """Behind the old road gate is a maintenance gap on the shop side.

    A crouched player clears the partly raised sheet. The actual opening
    through the masonry stays narrower than the gate and is lit from inside.
    """
    a, c = interval(sign, 1982, 2010)
    b = m.structural
    raised = 53 if sign < 0 else 0
    if raised:
        b((a, 72, WALK), (c, 180, 202), BRICK)
        b((a, 180, WALK+raised), (c, 276, 202), sides(BRICK, bottom=BASE))
        b((a, 276, WALK), (c, INNER, 202), BRICK)
    else:
        b((a, 72, WALK), (c, INNER, 202), BRICK)
    gate = Elevation(m, (sign*1977, 274, WALK), "east" if sign < 0 else "west")
    gate.band(-128, 128, -5, 3, raised+4, 150,
              gate.front(fit("metal/metaldoor032a"), ZINC))
    gate.band(-128, 128, -5, 8, raised, raised+4, STEEL)
    for x in (-140, 140):
        gate.band(x-12, x+12, -5, 12, 0, 150, BASE)
        gate.band(x-10, x+10, 12, 16, 0, 33, IRON)
    gate.band(-164, 164, -5, 19, 150, 166, STEEL)
    m.finish()

def controls(m, inside):
    """Two independent means of moving the roller, one on each side."""
    x = -2187 if inside else -2041
    y, side = (INNER, -1) if inside else (OUTER, 1)
    h = WALK+55
    def part(a, b, s, t, z, q, tex):
        u, v = sorted((y+s*side, y+t*side))
        return m.brush((x+a, u, h+z), (x+b, v, h+q), tex, 8)
    if inside:
        parts = [part(-6, 6, 0, 5, -15, 15, NAVY),
                 part(-1, 1, 5, 12, -2, 10, STEEL),
                 part(-11, 11, 10, 14, -5, -2, "metal/metal_emergencystripe01a")]
    else:
        parts = [part(-12, 12, 0, 8, -14, 15, IRON),
                 part(-9, 9, 8, 10, -11, 12,
                      sides(STEEL, north=fit("props/doorbutton002a", 32, 64)))]
        m.trim((x-16, y, h+15), (x+16, y+15, h+18), ZINC)
    m.entity("func_button", (x, y+side*4, h), targetname=INSIDE if inside else OUTSIDE,
             spawnflags=1025, children=parts, wait=.59, sounds=3)


def service_bay(m, sign):
    x, b, t = sign*WINCH, m.structural, m.trim
    a, c = x-52, x+52
    # The moving sheet rises into an actual slot. Neither the stop nor
    # the old steel track ever shares a face with the rolling plate.
    if sign < 0:
        b((a, INNER, WALK+115), (c, 463, 202), CONC)
        b((a, 476, WALK+115), (c, OUTER, 202), BRICK)
        m.entity("func_door", (x, 470, WALK+57), targetname=SHUTTER, children=[
            m.brush((a, 466, WALK+5), (c, 472, WALK+115),
                    sides(IRON, north=fit(LEAF), south=fit(LEAF)), 12),
            m.brush((a, 464, WALK), (c, 474, WALK+5), STEEL, 8)],
            movedir="-90 0 0", speed=47, wait=-1, lip=4, dmg=0,
            spawnflags=32768+512, noise1="Doors.Move6", noise2="Doors.FullOpen6")
        controls(m, False)
        controls(m, True)
    else:
        # The east opening was filled by a two-leaf transformer hatch.
        b((a, INNER, WALK), (c, 471, WALK+115), CONC)
        b((a, INNER, WALK+115), (c, OUTER, 202), BRICK)
        t((a, 471, WALK), (c, 476, WALK+115),
          sides(IRON, north=fit("metal/metaldoor013a")), 8)
        m.entity("infodecal", (x-19, 477, WALK+80), texture="decals/decalsigndanger001c")
        t((a, 476, WALK), (c, 491, WALK+4), BASE)
    # A low canopy protects the channel and the exterior control box.
    for j in (a-4, c+4):
        t((j-4, OUTER, WALK+18), (j+4, OUTER+6, WALK+115), STEEL)
        t((j-6, OUTER+7, WALK), (j+6, OUTER+17, WALK+24), BASE)
        m.girder("yz", (OUTER+4, WALK+101), (OUTER+27, WALK+128), j-2, j+2, 3.5, IRON)
    t((a-9, OUTER, WALK+115), (c+9, OUTER+11, WALK+128), ASHLAR)
    m.girder("yz", (OUTER, WALK+136), (OUTER+34, WALK+129), a-15, c+15, 4, ZINC)
    t((a-16, OUTER+33, WALK+124), (c+16, OUTER+36, WALK+132), STEEL)
    # A small, fixed fanlight well above the headroom of a hand cart.
    t((x-44, OUTER, WALK+144), (x+44, OUTER+2, WALK+190),
      sides(IRON, north=fit("glass/glasswindow008a", 256, 128)))
    for u in (x-46, x, x+46):
        t((u-2, OUTER+2, WALK+144), (u+2, OUTER+7, WALK+190), NAVY)
    for z in (139, 190):
        t((x-50, OUTER, WALK+z), (x+50, OUTER+9, WALK+z+5), STONE)
    t((x-45, OUTER+7, WALK+165), (x+45, OUTER+10, WALK+169), NAVY)
    m.finish()

    a, c = interval(sign, 2010, 2224)
    if sign > 0:
        b((a, 72, WALK), (c, INNER, 202), BRICK)
        return
    b((a, 72, WALK), (c, 145, 202), BRICK)
    b((a, 145, WALK+165), (c, INNER, 202), sides(CONC, bottom=CEILING))
    # The pit is at crouching height on the east side of the room.
    # Leave a full standing strip between the opening and the desk.
    t((a, 145, WALK), (a+5, INNER, WALK+53), NAVY)
    t((a+5, 145, WALK), (c, 150, WALK+53), NAVY)
    t((a, 145, WALK+53), (a+7, INNER, WALK+57), IRON)
    t((a+7, 145, WALK+53), (c, 152, WALK+57), IRON)
    for y in (207, 369):
        t((a, y-5, WALK+155), (c, y+5, WALK+165), STEEL)
        m.prop(CITY+"light_industrialbell01_on", (x, y, WALK+155), solid=0)
        m.lamp((x, y, WALK+115), WARM if y == 369 else PUBLIC, 84, 205)
    for u in (-2196, -2063):
        t((u-6, 145, WALK+57), (u+6, 156, WALK+165), IRON)
    # Maintenance desk underneath the duty board. A small personal
    # medicine cupboard is behind the chair, within reach from the aisle.
    def furniture(name, pos, yaw, *, solid=6):
        m.prop(name, pos, yaw, kind="dynamic_override", solid=solid,
               DisableBoneFollowers=1, fademindist=495, fademaxdist=730)
    furniture(CITY+"furnituretable002a", (-2142, 172, WALK+18.2), 90)
    furniture(CITY+"tools_wrench01a", (-2157, 171, WALK+36.33), -47, solid=0)
    furniture("props_lab/clipboard", (-2122, 175, WALK+36.38), 9, solid=0)
    furniture(CITY+"chair_stool01a", (-2148, 212, WALK-2.2), 90)
    t((-2180, 145, WALK+70), (-2106, 150, WALK+110), NAVY)
    t((-2175, 150, WALK+74), (-2111, 151, WALK+106),
      sides(IRON, north=fit("wood/woodwall009a")))
    furniture("props_wasteland/controlroom_filecabinet002a", (-2206, 328, WALK+34.84), 0)
    # Leave its two lower drawers alone. A white steel box, well above
    # the desk and out of the traffic running to the manual release.
    t((-2217, 238, WALK+39), (-2208, 277, WALK+78), IRON)
    m.entity("func_button", (-2206, 257, WALK+58), targetname="sq_bandage",
             spawnflags=1025, wait=.66, sounds=3, children=[
                 m.brush((-2208, 240, WALK+41), (-2205, 275, WALK+76),
                         "metal/metalwall086a", 8),
                 m.brush((-2205, 254, WALK+48), (-2204, 261, WALK+69), NAVY, 8),
                 *[m.brush((-2205, j, WALK+55), (-2204, j+7, WALK+62), NAVY, 8)
                   for j in (247, 261)],
                 m.brush((-2205, 271, WALK+53), (-2202, 273, WALK+64), IRON, 8)])
    m.finish()


def courts(m):
    for sign in (-1, 1):
        abutment(m, sign)
        rolling_gate(m, sign)
        service_bay(m, sign)
        # Follow the public passage from the street to both sides of
        # the bridge pier. Don't let a standing NPC plan the crawl.
        for u, y in ((1418, 575), (1587, 553), (1741, 560), (1741, 456),
                     (1711, 390), (1711, 279), (1705, 140), (1537, 164),
                     (1199, 267), (902, 291), (1924, 558), (2095, 563)):
            m.node(sign*u, y, WALK+6)
