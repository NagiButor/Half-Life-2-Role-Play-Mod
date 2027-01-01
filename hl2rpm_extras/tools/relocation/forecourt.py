"""The view out of the booking hall, in the coordinate system of the square.

The playable square and the window view use one survey. Only architecture
that reads through a window has a second representation. In particular the
south view contains no shops, AI, moving doors, route triggers or loot.
"""
from __future__ import annotations

from architecture import SKY, fit, sides
from facades import Elevation, FAMILIES, bay, BT, SEAM, TIN, COPPER
from interchange import HUB, EDGE, PIERS
from tram_gardens import silhouettes
from labour_exchange import FRONT as OFFICE, exchange
from railway import BASE, CONC, IRON, NAVY, STEEL, WHITE, ZINC

STEP = 1056
WALK = -42
LANE = -48
DECK = 228
WEST, EAST, SOUTH, NORTH = -2400, 2400, -2272, 1312
NEWS = -363, -235
SUPPORTS = (-1824, -1260, -676, 484, 1328, 1810)
LAMPS = (-1022, -495, -196, 284, 735, 1514)
VIADUCT_STAIRS = (-673, 1127)
PARAPET = (-1508, -427, 637, 1572)
PLOTS = (
    # street corner, outward normal, family, bays, floors, entrance,
    # bay in HU, building depth, occupied balconies and chimneys
    ((-1740, -980), "east", "mustard", 7, 4, 2, 146, 410, (1, 3), (2, 5)),
    ((1640, 24), "west", "office", 4, 3, 2, 144, 416, (), (1,)),
    ((1840, -552), "west", "apricot", 3, 5, 1, 140, 340, (2,), (1,)),
    ((-270, -1560), "north", "limestone", 4, 5, 2, 152, 416, (1,), (1,)),
    ((-878, -1712), "north", "apricot", 6, 3, 1, 145, 370, (0, 3), (2, 4)),
    ((-1748, -1570), "north", "office", 4, 4, 1, 146, 412, (), (0,)),
    ((1050, -1536), "north", "ministry", 5, 5, 2, 156, 511, (), (0, 4)),
    ((1682, -1688), "north", "mustard", 4, 4, 2, 158, 381, (2,), (0, 3)),
    ((2354, -1568), "north", "limestone", 4, 4, 1, 168, 464, (0, 3), (1, 2)),
    ((-2294, 772), "south", "office", 5, 4, 1, 148, 502, (), (1,)),
    ((-1554, 940), "south", "limestone", 4, 3, 2, 140, 352, (1,), (2,)),
    ((1100, 984), "south", "apricot", 4, 3, 2, 147, 313, (1,), (2,)),
    ((1688, 656), "south", "limestone", 4, 4, 2, 162, 580, (2,), (1,)),
)


def seal(m, entry):
    """Stop at the far row. Keep the high shed within its old tight seal."""
    b, lip = m.structural, entry-32
    back = entry-STEP+SOUTH
    b((WEST-16, back-16, 960), (EAST+16, lip, 976), SKY, 64)
    b((WEST-16, back-16, -112), (EAST+16, back, 960), SKY, 64)
    b((-992, lip, 752), (992, lip+16, 960), SKY, 64)
    for a, c in ((WEST-16, WEST), (EAST, EAST+16)):
        b((a, back, -112), (c, lip, 960), SKY, 64)
    for a, c in ((WEST-16, -992), (992, EAST+16)):
        b((a, lip, -112), (c, lip+16, 960), SKY, 64)


def background(m, offset):
    """Match the window/door and roof lines. Batch the upper-floor lights
    by storey, using the same facade atlas as the close-range version."""
    for (x, y), face, family, n, floors, door, pitch, depth, balconies, smoke in PLOTS:
        wall, foot, entrance, first, light, attic, roof, trim = FAMILIES[family]
        e = Elevation(m, (x, y+offset, WALK), face)
        w, h = n*pitch, 160+(floors-1)*138
        # Short returns, angled roofs and end walls close off the otherwise
        # empty view between plots. The north side is behind the passenger.
        if face == "south":
            continue
        e.band(0, w, -min(depth, 244), 0, 0, h+80, BT+wall, 48)
        def strip(lo, hi, bottom, top, pattern, width=512, height=512):
            if lo < hi:
                surf = bay(pattern, width, height, hi-lo)
                e.band(lo*pitch, hi*pitch, 0, 4, bottom, top, e.front(surf, BT+wall), 40)
        if (x, y) == OFFICE:
            strip(0, door-1, 0, 145, foot)
            strip(door-1, door, 0, 145, wall)
            e.band(door*pitch, (door+1)*pitch, 0, 4, 0, 145, "metal/metalcombine001", 32)
            strip(door+1, door+2, 0, 145, wall)
            strip(door+2, n, 0, 145, foot)
        else:
            strip(0, door, 0, 145, foot)
            strip(door, door+1, 0, 145, entrance)
            strip(door+1, n, 0, 145, foot)
        e.band(0, w, 0, 16, 145, 160, trim, 40)
        strip(0, n, 160, 298, first)
        if floors > 2:
            e.band(0, w, 0, 4, 298, h,
                   e.front(fit(BT+light, 512, 512, n, floors-2), BT+wall), 40)
        strip(0, n, h, h+72, attic, height=256)
        e.band(0, w, 0, 16, h+72, h+80, trim, 48)
        e.pitch(-7, w+7, -244, 20, h+80, 98, 104, roof)
        for slot in smoke:
            e.stack((slot+.5)*pitch, -112, h+84, width=40, height=165)
        m.finish()


def island(m, offset):
    """The newspaper stand and the fare office flank the distant arch."""
    t = m.trim
    x, y = NEWS[0], NEWS[1]+offset
    stand = Elevation(m, (x, y, WALK), "north")
    b = stand.band
    b(-96, 96, -148, 0, 0, 121, SEAM, 32)
    b(-96, 96, 0, 5, 0, 43, NAVY, 32)
    b(-85, 85, 0, 2, 43, 97, stand.front(fit("building_template/building_trainstation_template003a"), IRON), 32)
    b(-93, 93, 0, 46, 39, 44, STEEL, 32)
    b(-119, 119, -173, 27, 121, 131, COPPER, 32)
    stand.pitch(-119, 119, -173, 27, 131, 37, 77, COPPER)
    b(-45, 45, -102, -48, 167, 174, TIN, 32)
    m.girder("yz", (y+6, WALK+103), (y+52, WALK+95), x-92, x+92, 4, TIN)
    stand.sign("paper", 0, 56, 93, 170, 18, 4)
    m.finish()
    x, y = HUB
    contour = [(x+dx, y+dy+offset) for dx, dy in EDGE]
    for lo, hi, surf in ((121, 132, WHITE), (132, 136, NAVY)):
        m.detail.append(m.prism("xy", contour, WALK+lo, WALK+hi, ZINC, 32, edge=surf))
    for x, y in PIERS:
        t((x-5, y-5+offset, WALK), (x+5, y+5+offset, WALK+121), STEEL, 32)
    t((451, offset-644, WALK), (570, offset-499, WALK+121), NAVY, 32)
    t((447, offset-639, WALK+16), (451, offset-504, WALK+104), STEEL, 32)
    t((445, offset-648, WALK+110), (574, offset-491, WALK+121), IRON, 32)
    m.finish()


def seen_from_hall(m, entry):
    """Only the far side of these structures is ever seen up close."""
    b, t = m.structural, m.trim
    offset = entry-STEP
    front_y = entry-304
    from terez_bays import iron, station_setts, walk
    paving = sides(top=station_setts(offset))
    walk(m, WALK, -112, offset, distant=True)
    iron(m, WALK, offset, distant=True)
    for a, c in ((WEST, -992), (992, EAST)):
        b((a, front_y, -112), (c, entry-32, WALK), paving, 40)

    b((WEST, 117+offset, 202), (EAST, 436+offset, DECK), BASE, 40)
    for y in (164, 236, 315, 388):
        t((WEST, y-6+offset, 193), (EAST, y+6+offset, 202), BASE, 40)
    for x in SUPPORTS:
        t((x-32, offset+200, WALK), (x+32, offset+340, 169), CONC, 32)
        t((x-74, offset+161, 169), (x+74, offset+384, 194), BASE, 32)
        for s in (-1, 1):
            corners = [(x+s*32, 119), (x+s*69, 169), (x+s*32, 169)]
            m.detail.append(m.prism("xz", corners, offset+206, offset+333, CONC, 32))
        t((x-66, offset+167, 194), (x+66, offset+378, 202), STEEL, 32)
    # A passenger looking over the road can see across the parapet,
    # and below it the line of suspended lamps and inclined steel stairs.
    for lo, hi, mat in ((199, 218, CONC), (218, 225, STEEL)):
        t((WEST, offset+436, lo), (EAST, offset+438, hi), mat, 48)
    # The thin uprights sit inboard of both edges. A flush line of 43
    # posts splits a single long BSP edge into collinear zero-area faces.
    t((WEST, offset+417, 228), (EAST, offset+437, 238), BASE, 48)
    t((WEST, offset+425, 273), (EAST, offset+429, 276), IRON, 48)
    for x in range(-2310, EAST, 110):
        t((x-1, offset+426, 238), (x+1, offset+428, 273), IRON, 48)
    for x in LAMPS:
        m.prop("props_c17/light_industrialbell01_on", (x, offset+277, 202), solid=0)
    for x in PARAPET:
        m.prop("props_c17/lamppost03a_off", (x, offset+413, DECK), 180, solid=0)
    for x in VIADUCT_STAIRS:
        for y, low in ((-407, WALK), (-99, 93)):
            m.girder("yz", (offset+y, low), (offset+y+216, low+135), x-57, x+57, 16, STEEL)
            for u in (x-53, x+53):
                m.girder("yz", (offset+y, low+44), (offset+y+216, low+179),
                         u-2, u+2, 4, IRON)
                for dy in (0, 108, 216):
                    h = low+dy*135/216
                    t((u-1, offset+y+dy-1, h), (u+1, offset+y+dy+1, h+44), IRON, 32)
        t((x-57, offset-191, 80), (x+57, offset-99, 93), STEEL, 32)
        for u in (x-53, x+53):
            for v in (-178, -113):
                t((u-4, offset+v-4, WALK), (u+4, offset+v+4, 80), STEEL, 32)
    m.finish()

    island(m, offset)
    silhouettes(m, WALK, offset, distant=True)
    background(m, offset)
    exchange(m, WALK, offset, distant=True)
