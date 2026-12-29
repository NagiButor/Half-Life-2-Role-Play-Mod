"""The former tram interchange on the east half of West Square.

The island is a little older than the flyover. The passenger route from
the station to the towpath passes the long side of the canopy. Its short
side opens to the rails. The city has run a public-address line through
the old fare office and locked the public ticket windows.
"""
from __future__ import annotations

from architecture import Surface, fit, sides
from civic import enamel
from railway import (BASE, CEILING, CONC, GRANITE, IRON, NAVY, POST,
                     STEEL, TIMBER, WARM, WHITE, ZINC)


# The pedestrian crossing runs from x -51 to 82. Leave a second clear
# lane between that axis and the first upright, even at the broad eave.
HUB = (420, -574)
PIERS = ((299, -477), (299, -665), (593, -477), (593, -665))
# Horizontal tangents give the mason an exact fixing line for the fascia.
EDGE = ((-38, -192), (38, -192), (108, -173), (168, -137), (209, -89),
        (230, -30), (230, 30), (209, 89), (168, 137), (108, 173),
        (38, 192), (-38, 192), (-108, 173), (-168, 137), (-209, 89),
        (-230, 30), (-230, -30), (-209, -89), (-168, -137), (-108, -173))
STEPS = ((-1, -3), (1, -3), (3, -1), (3, 1),
         (1, 3), (-1, 3), (-3, 1), (-3, -1))
LINO = Surface("tile/tilewall006a", .19, .19)
ENAMEL = "metal/metalwall052a"
SHUTTER = Surface("metal/metalwall050a", .23, .22)


def canopy(m, z):
    t = m.trim
    x, y = HUB

    def ellipse(k):
        return [(x+round(dx*k), y+round(dy*k)) for dx, dy in EDGE]

    def plate(points, lo, hi, lid, facing):
        m.detail.append(m.prism("xy", points, z+lo, z+hi, lid, 16, edge=facing))

    # A fascia on the outside of the concrete, a thin drip course below.
    # Only one convex brush per course. No radial seams on the soffit.
    plate(ellipse(.986), 121, 124, CEILING, BASE)
    plate(ellipse(1), 124, 132, CONC, WHITE)
    plate(ellipse(1.009), 132, 135, ZINC, NAVY)
    plate(ellipse(.967), 135, 136, IRON, STEEL)
    m.finish()

    for i, (px, py) in enumerate(PIERS):
        # Cast octagonal columns with a wider skirt and flared head.
        for r, low, high, mat in ((5, 0, 6, GRANITE), (4, 6, 24, BASE),
                                  (3, 24, 103, CONC), (4, 103, 111, CONC),
                                  (6, 111, 118, BASE)):
            plate([(px+u*r, py+v*r) for u, v in STEPS], low, high, mat, mat)
        t((px-21, py-21, z+118), (px+21, py+21, z+121), CONC)
        # Rain leaders run on the blind side of the west supports.
        if i < 2:
            t((px-13, py-2, z+8), (px-9, py+2, z+106), ZINC)
            for h in (19, 80):
                t((px-14, py-3, z+h), (px-8, py+3, z+h+2), IRON)
        m.finish()

    # The roof was converted into a public address tower. A steel saddle
    # sits on its original vent plinth, with the feed straight down into
    # the locked fare office. The horns point to the platform and station.
    x, y = 505, -584
    plate([(x+u*15, y+v*13) for u, v in STEPS], 136, 148, BASE, CONC)
    plate([(x+u*16, y+v*14) for u, v in STEPS], 148, 151, STEEL, NAVY)
    for a in (-16, 16):
        t((x+a-3, y-19, z+151), (x+a+3, y+19, z+175), IRON)
    for h in (156, 172):
        t((x-20, y-5, z+h), (x+20, y+5, z+h+4), STEEL)
    t((x-4, y-4, z+151), (x+4, y+4, z+264), NAVY)
    for h in (183, 226, 243):
        t((x-6, y-6, z+h), (x+6, y+6, z+h+3), STEEL)
    for s, h in ((1, 208), (-1, 235)):
        m.prop("props_wasteland/speakercluster01a", (x, y+s*18, z+h),
               90*s, solid=0, fademindist=3000, fademaxdist=3650)
    for dy in (-13, 13):
        t((x-23, y+dy-2, z+151), (x-19, y+dy+2, z+164), NAVY)
    m.finish()

def fare_office(m, z):
    t = m.trim
    # A single closed core. Its original teller window faces west.
    # The tracks on the vertical face are the shutter guides.
    m.structural((451, -644, z), (570, -499, z+121), LINO)
    t((448, -647, z), (573, -496, z+12), BASE)
    t((447, -648, z+12), (574, -495, z+15), GRANITE)
    for y0 in (-647, -502):
        for x0 in (448, 567):
            t((x0, y0, z+15), (x0+6, y0+6, z+112), NAVY)
    t((447, -648, z+112), (574, -495, z+116), ZINC)
    t((444, -652, z+116), (577, -491, z+121), STEEL)
    for y0 in (-639, -532):
        t((447, y0, z+15), (451, y0+28, z+90),
          sides(NAVY, west=fit(ENAMEL, 512, 256)))
        t((446, y0-1, z+84), (450, y0+29, z+87), STEEL)
    t((430, -618, z+39), (451, -525, z+42), TIMBER)
    t((429, -619, z+42), (450, -524, z+44), STEEL)
    t((448, -609, z+44), (451, -534, z+94), IRON)
    for y in (-611, -536):
        t((444, y, z+44), (448, y+4, z+98), NAVY)
        t((435, y, z+27), (450, y+4, z+39), IRON)
    for i in range(10):
        h = 44+i*5
        t((446, -607, z+h), (448, -536, z+h+4), SHUTTER)
    t((442, -613, z+92), (450, -530, z+98), STEEL)
    t((443, -580, z+46), (446, -563, z+49), IRON)
    # The office still has its old clerestory above the roll-down shutter.
    for i in range(4):
        y = -638+i*34
        t((447, y, z+99), (451, y+32, z+111),
          sides(NAVY, west=fit("building_template/building_trainstation_template003b")))
    t((446, -640, z+97), (451, -502, z+99), STEEL)
    m.finish()

    # The service door is flush on the road side. The new electrical
    # conduit follows the solid strip between the old case and the door.
    t((570, -610, z), (575, -556, z+94), sides(IRON, east=fit("metal/metaldoor018a")))
    for a in (-613, -556):
        t((570, a, z), (577, a+3, z+95), NAVY)
    t((571, -613, z+94), (577, -553, z+98), STEEL)
    t((575, -564, z+39), (578, -559, z+51), ZINC)
    t((577, -565, z+42), (581, -561, z+46), IRON)
    m.prop("props_lab/powerbox02a", (576, -526, z+57), solid=0)
    t((571, -528, z+65), (575, -524, z+121), IRON)
    for h in (74, 108):
        t((570, -530, z+h), (576, -522, z+h+3), STEEL)
    m.finish()

    # Timber timetable in a worn aluminium frame at approaching eye level.
    t((456, -499, z+34), (561, -492, z+99), NAVY)
    t((454, -499, z+99), (563, -488, z+102), STEEL)
    t((457, -493, z+32), (560, -489, z+35), ZINC)
    enamel(m, "tram_schedule", (508, -490, z+67), "north", 98, 60)
    # Long stop blind. Suspended on two angle irons, legible from the
    # north approach and clear of tall actors crossing underneath.
    for x in (317, 433):
        t((x-2, -431, z+93), (x+2, -426, z+121), STEEL)
    t((301, -434, z+86), (449, -427, z+118), IRON)
    enamel(m, "tram_stop", (375, -424, z+102), "north", 144, 28, thickness=3)
    enamel(m, "tram_end", (375, -437, z+102), "south", 144, 28, thickness=3)
    m.finish()


def waiting(m, z):
    t = m.trim
    # The bench at the back still looks over the tram rails. The long
    # side has a windbreak. One pane was replaced with plywood.
    for x, y, yaw in ((485, -681, -90), (276, -569, 180)):
        m.prop(POST+"benchoutdoor01a", (x, y, z+11.5), yaw)
    for y in (-648, -597, -545, -493):
        t((296, y-2, z+4), (302, y+2, z+105), STEEL)
    for h, mat in ((4, GRANITE), (27, TIMBER), (34, TIMBER), (82, NAVY), (104, STEEL)):
        t((296, -654, z+h), (302, -487, z+h+4), mat)
    # The glazing is a thin breakable insert, independent of the bench.
    for y in (-646, -595, -543):
        t((298, y, z+86), (301, y+48, z+104), NAVY)
        if y == -646:
            for offset in range(4):
                at = y+offset*12
                t((298, at, z+38), (301, at+11, z+82), "wood/woodwall002a")
            m.girder("yz", (y+2, z+45), (y+45, z+76), 295, 298, 5, TIMBER)
            continue
        pane = m.brush((298, y, z+38), (300, y+48, z+82), Surface("glass/glasswindow007a", .22, .22))
        m.entity("func_breakable", (299, y+24, z+60), children=[pane],
                 material=0, health=7, spawnflags=0, ExplodeDamage=0, ExplodeRadius=0,
                 rendermode=0, renderamt=255, PerformanceMode=1)
    m.finish()
    # No passage between the bench and the wall. Cast curb behind the legs.
    t((432, -665, z), (533, -650, z+10), BASE)
    for h in (21, 29):
        t((432, -669, z+h), (535, -665, z+h+6), TIMBER)
    for a in (440, 523):
        t((a, -665, z+9), (a+4, -660, z+36), STEEL)
    m.prop(POST+"trashcan_indoor001b", (587, -715, z+20))
    m.prop("props_junk/garbage_newspaper001a", (475, -681, z+18), 16,
           kind="dynamic_override", solid=0, DisableBoneFollowers=1, disableshadows=1,
           fademindist=524, fademaxdist=771)
    # An unshielded lamp on the station side lights the destination blind.
    m.prop("props_c17/light_domelight02_on", (420, -403, z+120), solid=0)
    m.lamp((420, -401, z+104), (251, 224, 173), 28, 151)
    for x, y in ((384, -513), (383, -661)):
        m.prop("props_c17/light_domelight02_on", (x, y, z+120), solid=0)
        m.lamp((x, y, z+104), WARM, 55, 217)
    m.finish()


def interchange(m, z):
    canopy(m, z)
    fare_office(m, z)
    waiting(m, z)
