"""West Station Square, City 27.

Terez runs east-west over the old tram stop. The street descends the
opposite way, between the kiosks and the boarding houses. An iron stair
and a service stair put the player on the bridge, while the loading crew
use the sheltered ground below. Station and street share the south doors
and the same Hammer lattice in the campaign atlas.
"""
from __future__ import annotations

from architecture import District, Surface, fit, fitted_panel, sides, SKY, ND
from foundry import path as casting, ROSE
from civic import enamel, rail, stairs, skyline
from doorways import platform, portal
from postvan import mail_van
from terez import control, ramp
from underpass import courts
from tram_gardens import gardens
from labour_exchange import FRONT as OFFICE, exchange
from canal import feed_wires, substation
from chemist import street as chemist_front, receiving_case
from repair import repair
from interchange import interchange
from depot import motor_car, shed
from market_gate import throat, tramway_returns
from tram412 import ORIGIN as CAR, PICKUP_Z
from facades import Elevation, PITCH, SEAM, TIN
import hall_roof
from hall import (landing, head, batter, window, arcade, SIDE_AXIS, WOOD,
                  entrance_floor, hall_floor)
from railway import (ASHLAR, BASE, BRICK, CEILING, CONC, CURB, GRANITE, IRON, LIME,
                     NAVY, NEUTRAL, POST, PUBLIC, RUBBLE, SLABS, STATION,
                     STEEL, STONE, TIMBER, WARM)

from forecourt import (STEP, WALK, LANE, DECK, WEST, EAST, SOUTH, NORTH, NEWS,
                       PLOTS, SUPPORTS, LAMPS, PARAPET, VIADUCT_STAIRS)

ROAD = "concrete/concretefloor036a"
ASPHALT = "concrete/concretefloor026a"
SETTS = "brick/brickfloor001a"
PAVERS = "concrete/concretefloor023a"
GRID = "metal/metalfloor007a"
NINE = "props_c17/"


PAINT = "concrete/concretefloor033y"
CROSSINGS = range(-1302, -941, 34)


def stop_line(p, q, pattern=None):
    """Keep the weathered paint in the four white bands of the HL2 road.

    A track joint can cut a stripe in half. Use the *uncut* stripe for
    both sets of UVs so a crack runs through without starting over.
    """
    x0, y0 = p
    x1, y1 = q
    if pattern:
        i = (y0-pattern.start)//pattern.step
        y0, y1 = pattern[i], pattern[i]+16
    else:
        i = x0//153 + y0//31
    rotate = y1-y0 > x1-x0
    w, h = ((y1-y0, x1-x0) if rotate else (x1-x0, y1-y0))
    u, v = max(.18, w/424), max(.14, h/78)
    # The top face basis is +X,-Y or -Y,-X after a quarter turn.
    s, t = (y1/u, x1/v) if rotate else (-x0/u, y1/v)
    return Surface(PAINT, u, v, (44+s) % 512, (25+128*(i % 4)+t) % 512, rotate=rotate)


def paving(m, start, end, spans, lo, hi, depth, top, material, *, along_x=False, edge=ND, pattern=None):
    """One level wearing surface with white inlays. No stacked paint faces."""
    def piece(a, c, finish):
        if a >= c:
            return
        p, q = ((a, lo), (c, hi)) if along_x else ((lo, a), (hi, c))
        if finish is None:
            finish = stop_line(p, q, pattern)
        m.trim((*p, depth), (*q, top), sides(edge, top=finish), 32)

    cursor = start
    for a, c in spans:
        if a < cursor or c > end or a >= c:
            raise ValueError("overlapping or inverted road marking")
        piece(cursor, a, material)
        piece(a, c, None)
        cursor = c
    piece(cursor, end, material)


def tram_crossing(m):
    """Traces of paint in the tarmac and setts, all at the wearing surface.

    Only the unpainted road and a shallow seat for the crossing cut VIS.
    The little changes of finish at each rail belong to the same detail.
    """
    lo, hi = -51, 82
    start, end = -1331, -941
    road = Surface(ASPHALT, .34, .34)
    concrete = Surface("concrete/concretefloor038a", .19, .21)
    b, t = m.structural, m.trim
    b((WEST, SOUTH, -112), (lo, NORTH, LANE), sides(top=road), 32)
    b((hi, SOUTH, -112), (EAST, NORTH, LANE), sides(top=road), 32)
    b((lo, SOUTH, -112), (hi, start, LANE), sides(top=road), 32)
    b((lo, end, -112), (hi, NORTH, LANE), sides(top=road), 32)
    bed = LANE - 4
    b((lo, start, -112), (hi, end, bed), ND, 32)

    def inlay(a, c, surface, top):
        slots = [(max(a, y), min(c, y+16)) for y in CROSSINGS
                 if min(c, y+16)-max(a, y) >= 2]
        paving(m, a, c, slots, lo, hi, bed, top, surface,
               edge=ASPHALT if top > LANE else ND, pattern=CROSSINGS)

    cursor = start
    for centre in (-1219, -1053):
        a, c = centre-59, centre+59
        inlay(cursor, a, road, LANE)
        for x0, x1 in ((-2112, lo), (hi, 1558 if centre == -1053 else 2112)):
            t((x0, a, LANE), (x1, c, LANE+1), sides(ASPHALT, top=concrete))
        if centre == -1053:
            # A U-shaped stop line at the photograph point. The steel rails
            # sit on top of this bed and remain visible across both arms.
            for x0, x1, marks in (
                    (1558, 1567, [(-1110, -995)]),
                    # The two short corner strokes are separate stencils.
                    (1567, 1570, []),
                    (1570, 1627, [(-1110, -1103), (-1002, -995)]),
                    (1627, 2112, [])):
                paving(m, a, c, marks, x0, x1, LANE, LANE+1, concrete, edge=ASPHALT)
        inlay(a, c, concrete, LANE+1)
        for y in (centre-31, centre+31):
            # One continuous rail head with a rolled shoulder. The four
            # heads share a single worn height at the crossing. No second
            # iron strip just below the polished face.
            section = [(y-4, LANE+1), (y+4, LANE+1), (y+2, LANE+2), (y-2, LANE+2)]
            m.detail.append(m.prism("yz", section, -2112, 2112, IRON, 32,
                                    edge=(IRON, ND, IRON, STEEL)))
        cursor = c
    inlay(cursor, end, road, LANE)
    m.finish()


def perimeter(m):
    """World solids stop all the way at the skyline and under the service lanes."""
    b = m.structural
    b((WEST-16, SOUTH-16, 1272), (EAST+16, NORTH+16, 1288), SKY, 64)
    b((WEST-16, SOUTH-16, -112), (WEST, NORTH+16, 1272), SKY, 64)
    b((EAST, SOUTH-16, -112), (EAST+16, NORTH+16, 1272), SKY, 64)
    b((WEST, SOUTH-16, -112), (EAST, SOUTH, 1272), SKY, 64)
    # Let the sealed room behind the public windows straddle the back
    # boundary. The rest of the sky remains tight to the street.
    for a, c in ((WEST, -560), (560, EAST)):
        b((a, NORTH, -112), (c, NORTH+16, 1272), SKY, 64)
    hall_roof.rear_sky(m, NORTH, 1272)
    b((-560, NORTH, -112), (560, NORTH+16, -16), SKY, 64)
    # The former tram circle has two surviving straight rails. Cars
    # approach the station along side lanes, leaving a pedestrian island.
    tram_crossing(m)
    def pavement(x0, y0, x1, y1, mat=PAVERS):
        b((x0, y0, LANE), (x1, y1, WALK), sides(CURB, top=mat))
    from terez_bays import walk
    walk(m, WALK, LANE)
    for a, c in ((WEST, -1060), (1060, EAST)):
        pavement(a, -941, c, NORTH)
    for a, c in ((WEST, -270), (270, EAST)):
        pavement(a, SOUTH, c, -1331, SETTS)
    for s in (-1, 1):
        a, c = sorted((-768 if s < 0 else 676, s*1060))
        pavement(a, 607, c, NORTH)
        a, c = sorted((s*1006, s*1060))
        pavement(a, 300, c, 607)
    for x in (-768, 665):
        m.trim((x, -941, WALK), (x+11, 606, WALK+1), GRANITE)
    # The end plots precede the tram road. Provide a full-depth stone
    # footing between the track bed and the first return of each pavement.
    pavement(WEST, -994, -1696, -941)
    pavement(1792, -994, EAST, -941)
    for a, c in ((-2088, -270), (270, 2088)):
        m.trim((a, -1343, WALK), (c, -1331, WALK+1), GRANITE)
    for a, c in ((-1696, -1060), (-757, -270), (270, 665), (1060, 1792)):
        m.trim((a, -941, WALK), (c, -929, WALK+1), GRANITE)
    for a, c in ((-1708, -1696), (1792, 1804)):
        m.trim((a, -994, WALK), (c, -941, WALK+1), GRANITE)
    m.finish()


def parcel_office(m, sign):
    """A glimpse through the two barred lights beyond the loggias.

    Confiscated cases on the town side. The room overlooking the dispatch
    platform has been taken over by the inspectors. Keep both rooms shallow,
    behind fixed glass and entirely outside the public hall VIS area.
    """
    x = sign*928
    rear = STEP+128
    b, t = m.structural, m.trim
    # The public hall ends at x=560. A full pier still separates the rooms.
    a, c = sorted((560*sign, 876*sign))
    b((a, STEP+8, 0), (c, NORTH, 202), sides(BRICK, **{"west" if sign > 0 else "east": ASHLAR}))
    a, c = sorted((980*sign, 992*sign))
    b((a, STEP+8, 0), (c, NORTH, 202), BRICK)
    b((x-52, rear, 0), (x+52, NORTH, 202), BRICK)
    b((x-52, STEP+8, 164), (x+52, rear, 202), sides(BRICK, bottom=CEILING))
    wainscot = "metal/metalcombine002" if sign > 0 else NAVY
    for d in (-51, 49):
        t((x+d, STEP+8, 0), (x+d+2, rear, 45), wainscot)
    t((x-49, rear-4, 0), (x+49, rear, 45), wainscot)
    t((x-50, rear-6, 45), (x+50, rear, 48), IRON)
    # Avoid drawing the small, fixed paperwork and baggage beyond the
    # bridge. Physics-only props in a sealed display have no live bodies.
    def exhibit(model, u, v, z, yaw=0, roll=0):
        m.prop(model, (x+u, STEP+v, z), angles=(0, yaw, roll), solid=0,
               kind="dynamic_override",
               DisableBoneFollowers=1, fademindist=408, fademaxdist=657)

    if sign < 0:
        exhibit(NINE+"shelfunit01a", 0, 109, 0, 180)
        # Heights are the five board tops of shelfunit01a. Put flat
        # cases handle out, with the last case standing up on the rack.
        for u, z, yaw in ((-17, 42.24, 3), (-18, 59.81, -2),
                          (17, 59.81, 1), (13, 77.06, -4)):
            exhibit(NINE+"suitcase001a", u, 105, z+6.09, yaw, 90)
        exhibit(NINE+"suitcase001a", -5, 109, 102.98, -6)
        exhibit(NINE+"furnituretable002a", -10, 51, 18.2, 90)
        exhibit(NINE+"suitcase001a", -16, 49, 46.32, -12)
        exhibit("props_lab/clipboard", 11, 53, 36.38, 22)
    else:
        # The new backboard and reader are bolted onto an old parcel desk.
        t((x-48, rear-7, 48), (x+48, rear, 104), "metal/metalcombine001")
        t((x-49, rear-9, 104), (x+49, rear, 108), STEEL)
        exhibit(NINE+"furnituretable002a", -1, 41, 18.2, 90)
        exhibit("props_combine/combine_smallmonitor001", 13, 40, 38.99, -106)
        exhibit("props_lab/clipboard", -16, 34, 36.38, -13)
        exhibit(NINE+"lockers001a", -19, 103, 35.5, -90)
    m.prop(NINE+"light_domelight02_on", (x, STEP+62, 164), solid=0)
    m.lamp((x+10, STEP+54, 131), WARM if sign < 0 else PUBLIC, 61, 201)
    m.finish()


def wicket_view(m, rear):
    """Only the permanent parts of the checkpoint, in the view from the street.

    Keep the old wall openings and the gap in the inspection lane on
    their true axes. The shutters, reader, staff and movable wickets
    belong to the station BSP. The gallery cuts off sight above 181.
    """
    from hall import CAPSTONE, platform_guide
    masonry, t = m.structural, m.trim
    bay = STEP+600
    gate = STEP+697
    steel = "metal/metalcombine002"
    cheek = "metal/metalcombine001"
    wire = Surface("metal/metalfence007a", .21, .21)
    for a,b in ((-560,-458),(-270,-174),(174,270),(458,560)):
        masonry((a,bay,0), (b,bay+40,128), ASHLAR)
        masonry((a,bay,128), (b,bay+40,202), CAPSTONE)
    for a,b in ((-458,-270),(270,458)):
        masonry((a,bay,145), (b,bay+40,202), STONE)
    masonry((-560,bay+40,181),(560,STEP+776,202),IRON)
    masonry((-560,rear,0), (560,rear+16,202), sides(ASHLAR,south=BASE))
    # The return of the inspection gate. Its opening is 98 HU wide.
    platform_guide(m, STEP)
    for x in (-130,130):
        t((x-14,bay+40,19), (x+14,bay+72,181), IRON)
        t((x-17,bay+35,0), (x+17,bay+75,19), RUBBLE)
    for a,b in ((-158,-59),(59,176)):
        t((a,gate-14,0), (b,gate+16,129), steel)
    for x in (-54,54):
        t((x-5,gate-20,0), (x+5,gate+28,129), cheek)
        m.prop("props_combine/combine_light002a", (x,gate+32,75), 90, solid=0)
    t((-174,gate-22,129), (181,gate+31,152), steel)
    for a,b in ((-560,-425),(-425,-265),(-265,-158),(179,356),(379,556)):
        t((a,gate-4,0), (b,gate+12,25), steel)
        t((a,gate,25), (b,gate+3,126), sides(south=wire), 16)
        t((a,gate-6,126), (b,gate+12,133), steel)
    for x in (-425,-265,179,356,379):
        t((x-5,gate-8,0), (x+5,gate-6,142), cheek)
    t((356,gate-6,0), (379,gate+12,133), cheek)
    # A shallow lit return behind the mesh conveys the track side of
    # the gallery without a second set of tracks or an unsealed sky.
    for x in (-345,0,348):
        m.prop(NINE+"light_domelight02_on", (x,gate+53,181), solid=0)
        m.lamp((x,gate+65,116), PUBLIC, 124, 232)
    m.lamp((0,gate-41,127), WARM, 106, 226)
    m.finish()


def hall_view(m):
    """The first two bays seen from the street.

    They form a separate VIS area behind three portal windows. Only the
    architectural shell, lights and permanent fixtures cross this boundary.
    No scripts, actors, AI nodes, loose objects or extra surface controls.
    """
    b, t = m.structural, m.trim
    lip, far = STEP+32, STEP+838
    b((-992, STEP-32, LANE), (992, STEP, 0), sides(BASE, top=GRANITE))
    entrance_floor(m, STEP, STEP, NORTH, LANE, BASE)
    b((-560, NORTH, -16), (560, far+16, 0), sides(BASE, top=hall_floor(STEP)))
    hall_roof.slab(m, STEP, (-992, STEP+8), (992, NORTH), 391, BRICK)
    hall_roof.slab(m, STEP, (-576, NORTH), (576, far+16), 218, BRICK)
    hall_roof.curb(m, STEP, boundary=NORTH)
    # Splayed window openings are detailed in front of a rectangular seal.
    # The blue leaves and jambs divide the centre after the VIS cut.
    b((-448, STEP, 180), (448, STEP+8, 202), ASHLAR)
    b((-560, STEP+8, 180), (560, lip, 202), ASHLAR)
    for a, c in ((-448, -381), (-207, -112), (112, 207), (381, 448)):
        b((a, STEP, 0), (c, lip, 180), ASHLAR)
    for s in (-1, 1):
        x = s*SIDE_AXIS
        b((x-87, STEP, 0), (x+87, lip, 49), ASHLAR)
        a, c = sorted((448*s, 560*s))
        b((a, STEP+8, 0), (c, lip, 180), ASHLAR)
        parcel_office(m, s)
        a, c = sorted((560*s, 576*s))
        b((a, NORTH, 0), (c, far+16, 202), ASHLAR)
    for a, c in ((-112, -57), (57, 112)):
        b((a, STEP, 0), (c, lip, 32), ASHLAR)
    b((-57, STEP+8, 0), (57, lip, 32), ASHLAR)
    t((-57, STEP+10, 32), (57, lip, 118), STEEL)
    wicket_view(m, far)
    arcade(m, STEP, reveal=32)
    for x in (-205, -131):
        m.prop(POST+"bench_indoor001a", (x, STEP+316, 18.5), 180 if x < -168 else 0, solid=0)
    from hall_desk import island
    island(m, STEP+316, outside=True)
    # Profile of the old board and the three shutter surrounds is legible
    # at grazing angles. Do not duplicate the phone or the housing register.
    t((-560, STEP+349, 58), (-550, STEP+565, 130), IRON)
    enamel(m, "ledger", (-547, STEP+456, 95), "east", 202, 62, thickness=4)
    t((547, STEP+103, 108), (560, STEP+537, 142), NAVY)
    t((539, STEP+100, 142), (560, STEP+540, 145), WOOD)
    t((537, STEP+99, 37), (560, STEP+541, 42), WOOD)
    for offset in (116, 252, 388, 524):
        m.prop(casting("jamb"), (560, STEP+offset, 0), solid=0)
    for offset in (184, 320, 456):
        m.prop(casting("teller"), (560, STEP+offset, 0), solid=0)
    from rail_office import line, signs
    signs(m, STEP+320)
    line(m, STEP+320, outside=True)
    m.finish()


def terminal(m):
    """The public door, the taller train shed and the two booking pavilions."""
    e = Elevation(m, (0, STEP, 0), "south")
    hall_view(m)
    portal(m, "square", "westexit", "south", distance=118)
    m.prop(casting("latch"), (0, STEP, 0), solid=0)
    for axis, half in ((-SIDE_AXIS, 87), (0, 112), (SIDE_AXIS, 87)):
        x0, x1 = axis-half, axis+half
        if axis:
            e.band(x0-9, x1+9, 0, 19, 0, 43, RUBBLE)
            e.band(x0-14, x1+14, 0, 24, 43, 49, STONE)
        else:
            for a, c in ((-112, -57), (57, 112)):
                e.band(a, c, 0, 4, 0, 32, NAVY)
        window(m, axis, half, STEP, street=True)
        head(m, axis, STEP-20, half, 1, outside=True, body=STONE,
             dressed=True, bearing=(STEP,7,7,26))
        for x in (x0-7, x1+7):
            e.band(x-7, x+7, 0, 26, 33, 111, LIME)
            e.band(x-10, x+10, 0, 28, 0, 29, sides(RUBBLE, top=ND))
            batter(m, STEP, (29,x,10,STEP-28), (33,x,7,STEP-26), STONE)
    # The housing notice is on the left pier, within reading distance.
    # Opposite it the current administration has pasted a campaign sheet
    # on the old masonry. Keep the old name of the railway overhead.
    e.sign("arrivals", -168, 27, 76, 30, 45, 2)
    e.band(154, 182, 25, 26, 55, 111, e.front(fit("props/paperposter003a", 256, 512)))
    e.band(-448, 448, 0, 17, 180, 193, STONE)
    e.band(-448, 448, 0, 26, 193, 199, LIME)
    e.band(-448, 448, 0, 16, 199, 207, RUBBLE)
    for x in (-423, -168, 168, 423):
        e.band(x-17, x+17, 0, 25, 28, 163, STONE)
        # Return the two inner bases to the adjacent jambs. Both meet
        # at x=±190, with no intersecting pad or hidden light samples.
        half = 22 if abs(x)==168 else 25
        e.band(x-half, x+half, 0, 32, 0, 21, sides(RUBBLE, top=ND))
        batter(m, STEP, (21,x,half,STEP-32), (28,x,17,STEP-25), STONE)
        batter(m, STEP, (163,x,17,STEP-25), (169,x,23,STEP-31), STONE)
        e.band(x-23, x+23, 0, 31, 169, 180, sides(LIME, bottom=ND), 8)
    # The stock unbroken 1024 x 512 composition includes its own arch and
    # the shoulders of two towers. Crop exactly to the spring of the bow.
    glazed = Surface(ROSE, 896/912, 448/512, sx=512, sy=655*512/448)
    e.band(-448, 448, -8, 4, 207, 398, e.front(glazed, IRON))
    m.detail.append(m.prism("xz", [(-448, 398), (448, 398), (0, 655)],
                            STEP-4, NORTH, glazed, 32, edge=(SEAM, ND, SEAM)))
    m.prop(casting("apron"), (0, STEP-4, 207), solid=0)
    from station_clock import clock
    clock(m, "sq_terminus", (0, STEP-36, 429), -90)
    m.finish()
    for sign in (-1, 1):
        pavilion(m, e, sign)
    from requisition import east_office
    east_office(m,STEP)
    landing(m, STEP)

    m.lamp((0, STEP-76, 151), NEUTRAL, 130, 295)


def pavilion(m, e, sign):
    """Recessed balcony flanked by the two stair turrets of each office."""
    middle = sign*656
    lo, hi = middle-208, middle+208
    # Keep the returns structural. The windows are let into the masonry
    # behind the arcade, so they stay visible through the loggia.
    e.band(lo, hi, -256, -8, 391, 438, BRICK, world=True)
    e.band(lo, hi, -8, 28, 0, 438, BRICK, world=True)
    e.band(middle-104, middle+104, 28, 36, 0, 38, RUBBLE)
    for dx in (-156, 156):
        x = middle+dx
        e.band(x-52, x+52, 28, 86, 0, 438, BRICK, world=True)
        e.band(x-52, x+52, 86, 98, 0, 38, RUBBLE)
        for i, (z, top) in enumerate(((46, 163), (187, 297), (321, 431))):
            # Each single opening is a sash, not a tiled whole storey.
            e.band(x-37, x+37, 86, 88, z, top,
                   e.front(fit(STATION+("002d" if i == 1 else "002f")), STONE))
            for u in (x-44, x+44):
                e.band(u-7, u+7, 86, 96, z, top,
                       Surface(LIME, .25, .30, sy=(61+top/.30) % 512))
            e.band(x-52, x+52, 86, 101, z-8, z, STONE)
            e.band(x-52, x+52, 86, 99, top, top+7, STONE)
        m.prop(casting("lantern"), (x, STEP-43, 455), solid=0)
    for z, top, face in ((46, 163, "002c"), (186, 300, "002e"), (321, 431, "002f")):
        for x in (middle-51, middle+51):
            e.band(x-51, x+51, 28, 31, z, top, e.front(fit(STATION+face), STONE))
    e.band(middle-104, middle+104, 28, 46, 38, 46, STONE)
    for z in (163, 297):
        e.band(middle-104, middle+104, 28, 57, z, z+12, STONE)
        e.band(middle-104, middle+104, 28, 62, z+12, z+17, LIME)
    m.prop(casting("loge"), (middle, STEP-58, 180), solid=0)
    e.band(lo-5, hi+5, -248, 101, 438, 450, STONE)
    e.band(lo-7, hi+7, -251, 104, 450, 455, LIME)
    # Leave the turret drums clear of the ridge. Rain drains behind them.
    e.pitch(lo-3, hi+3, -249, -10, 455, 110, 97, SEAM)
    e.pitch(middle-97, middle+97, -82, 67, 455, 72, 67, SEAM, end=63)
    m.prop(casting("dormer"), (middle, STEP-64, 455), solid=0)
    # Two full-depth window reveals. The ground floor gives onto the
    # baggage rooms. The former clerks' flat above is dark on both sides.
    x = sign*928
    a, c = x-64, x+64
    for lo, top in ((0, 42), (166, 230), (354, 391)):
        e.band(a, c, -8, 22, lo, top, BRICK, world=True)
    for z in (42, 230):
        for l, r in ((a, x-43), (x+43, c)):
            e.band(l, r, -8, 22, z, z+124, BRICK, world=True)
        head(m, x, STEP-22, 43, 1, base=z+66, rise=44, width=10,
             outside=True, body=BRICK, dressed=True, bearing=(STEP-22,5,5,10))
        for j in (-48, 48):
            e.band(x+j-5, x+j+5, 22, 32, z, z+59, STONE, 8)
        # All three portions of the glass share exactly the stops of
        # the wood casement. The turned grille sits in the outer rebate.
        if z == 42:
            e.band(x-43, x+43, 16, 22, z, z+66, "tools/toolsclip")
            e.band(x-43, x+43, -2, 0, z+64, z+68, IRON)
            for lo, hi, count in ((0, 40, 4), (40, 64, 4), (68, 110, 1)):
                u, v = 86/(64*count), (hi-lo)/128
                shift = 64 if count == 1 else 0
                pane = Surface("glass/glasswindow008d", u, v,
                               (shift-(x-43)/u) % 512, ((z+hi)/v) % 128)
                e.band(x-43, x+43, -2, 0, z+lo, z+hi, e.front(pane), 8)
            e.band(x-43, x+43, -8, 0, z+110, z+124, BRICK, world=True)
        else:
            e.band(x-43, x+43, -8, 0, z, z+124,
                   e.front(fit("glass/glasswindow008a", 256, 128), BRICK), world=True)
        e.band(x-57, x+57, 22, 38, z-7, z, STONE, 8)
        e.band(x-54, x+54, 22, 34, z-11, z-7, LIME)
        m.prop(casting("parcel_light"), (x, STEP, z), solid=0)
    e.band(a, c, 22, 29, 0, 31, RUBBLE)
    e.band(a, c, 22, 34, 180, 193, STONE)
    e.band(a, c, 22, 38, 193, 199, LIME)
    e.band(a, c, 22, 31, 367, 382, STONE)
    e.band(a, c, 22, 37, 382, 391, LIME)
    e.pitch(a, c, -241, 36, 391, 62, 49, PITCH)
    m.finish()

def service_doors(m):
    """The civil inspection room backs on to the old station service stair.

    The sill of the barred window is at concourse level. The single steel
    access leaf opens on the lower street between the parapet and the
    apartment house, 42 units below it. Nothing projects onto the stairs.
    """
    # The western tenement ends at -994. Run up to that party wall and
    # dress the brick return seen from across the steps. Leave one old
    # bill pasted here, next to the confiscated cases.
    m.structural((-994, 940, WALK), (-992, NORTH, 391), BRICK)
    m.entity("infodecal", (-991, 983, 105), texture="decals/decalposter014b")
    e = Elevation(m, (992, 976, WALK), "south")
    b = e.band
    # Stepped footings, deep door reveal, heavy lintel and pressed steel
    # hood over the older enamel sign. The door jambs meet the threshold.
    b(0, 108, -336, -16, 0, 433, BRICK, world=True)
    for a, c in ((0, 24), (76, 108)):
        b(a, c, -16, 0, 0, 103, BRICK, world=True)
        b(a, c, 0, 8, 0, 26, RUBBLE)
        b(a, c, 0, 11, 26, 31, STONE)
    b(0, 108, -16, 0, 103, 433, BRICK, world=True)
    b(24, 76, -16, 9, 0, 4, ASHLAR)
    b(24, 76, -16, -11, 4, 103, e.front(fitted_panel("metal/metaldoor028b"), IRON))
    for u in (21, 79):
        b(u-3, u+3, 0, 5, 31, 103, ASHLAR)
        b(u-4, u+4, 0, 8, 99, 103, STONE)
    b(14, 86, 0, 11, 103, 110, STONE)
    b(22, 78, 0, 3, 112, 140, e.front(fit("props/sign_trainstation02", 128, 64), STEEL))
    b(15, 85, 0, 15, 141, 144, SEAM)
    # The reader is tied to the street door. Light only the little screen,
    # never the whole of the stone facing or the old mechanical latch.
    b(3, 17, 0, 6, 47, 70, "metal/metalcombine001")
    b(4, 16, 6, 7, 56, 68, e.front(fit("props/combine_display01b", 256, 256), IRON))
    b(4, 16, 6, 9, 49, 54, IRON)
    e.rainwater(96, 338)
    # The fire stair has fewer, narrower lights than the office.
    for z in (170, 293):
        b(17, 83, 0, 2, z, z+100, e.front(fit(STATION+"002b"), STONE))
        for l, r in ((10, 17), (83, 90)):
            b(l, r, 0, 9, z, z+100, STONE)
        b(8, 92, 0, 13, z-7, z, LIME)
        b(8, 92, 0, 11, z+100, z+107, STONE)
    b(0, 108, 0, 9, 145, 156, STONE)
    b(0, 108, 0, 13, 156, 161, LIME)
    b(0, 108, 0, 12, 409, 424, STONE)
    b(0, 108, 0, 17, 424, 433, LIME)
    e.pitch(0, 108, -329, 16, 433, 54, 44, SEAM)
    # Carry the coping and the plinth around the corners. The slightly
    # shorter caps stop just outside the archivolt at y=1025.
    for sign, start in ((-1, 940), (1, 976)):
        for z, h, projection, mat in ((0, 31, 6, RUBBLE), (31, 4, 8, STONE),
                                     (180, 13, 7, STONE), (193, 6, 10, LIME),
                                     (367, 15, 7, STONE), (382, 9, 10, LIME)):
            a, c = sorted((992*sign, (992-projection)*sign))
            m.trim((a, start, z), (c, STEP-22, z+h), mat)
    m.finish()


def streets(m):
    from daylight import LOT, house
    import tram_hotel
    import wire_court
    # Different frontage depths reveal the broken alignment of the old
    # street against the concrete bridge. The ground-floor arcade runs
    # towards the canal, between the ministry and the boarding house.
    for (x, y), face, family, bays, floors, door, width, depth, balconies, flues in PLOTS:
        shop = (x, y) == (-878, -1712)
        facade = Elevation(m, (x, y, WALK), face)
        if (x,y) == wire_court.LOT:
            wire_court.exchange(facade)
            continue
        if (x,y) == tram_hotel.LOT:
            tram_hotel.hotel(facade)
            continue
        if (x,y) == LOT:
            house(facade)
            continue
        facade.tenement(family, bays, floors, door=door, bay_width=width, depth=depth,
                        balcony=balconies, smoke=flues, shop_from=1 if shop else None,
                        sealed_door=(x, y) == OFFICE,
                        # The two far bays meet the viaduct retaining
                        # walls. Drain into the open street at the other end.
                        drain=19 if x in (-1748, 1688) else bays*width-19)
        if shop:
            chemist_front(facade)

    # The opposite side flight exposes the party wall at the end of the row.
    west = Elevation(m, (1688, 984, WALK), "west")
    west.stair_return(328, 4, "limestone", southern=True, bays=2)

    # The last house steps forward again at the stop. Turn its own
    # gutter and ashlar around the setback, clear of the chemist's
    # downpipe. The old bill site ends where the outer quoin starts.
    end_house = Elevation(m, (-1748, -1712, WALK), "east")
    end_house.stair_return(142, 4, "office", blind=True)
    m.entity("infodecal", end_house.p(65, 1, 77), texture="decals/decal_posters003a")

    # One-bay returns visible at eye level from the tram pavement.
    # The delivery notice faces along the rails towards the old car.
    side = Elevation(m, (-878, -1560, WALK), "west")
    side.stair_return(152, 5, "limestone", blind=True)
    receiving_case(side)
    Elevation(m, (1050, -1688, WALK), "east").stair_return(152, 5, "ministry")
    Elevation(m, (1682, -1568, WALK), "west").stair_return(120, 4, "limestone")

    b, t = m.structural, m.trim
    courts(m)
    # A three-unit skin built onto the old tenement. The car barn and
    # checkpoint already close the track ends. Backing walls here used
    # to cut straight through both houses and their corner courses.
    t((-2117, -983, WALK), (-1740, -980, 218), BRICK)
    service_doors(m)
    b((-2400, 980, WALK), (-2180, NORTH, 315), BRICK)
    substation(m, LANE, WALK)


def flyover_steps(m, x):
    """Steel flights. The bent rails carry across the intermediate landing."""
    a, c = x-57, x+57
    start, lower, upper = -407, -191, -99
    mid = 93
    for y, end, z, top in ((start, lower, WALK, mid), (upper, 117, mid, DECK)):
        stairs(m, "y", y, end, a, c, z, top, 18, decking=GRID, outer=True,
               square_ends=True, riser=OLD_METAL)
    # The two support pairs terminate against the model's foot plates.
    # The made-up deck sits on the long angle between those plates.
    m.trim((a, lower, 87), (c, upper, mid), sides(STEEL, top=GRID))
    for u in (a+5, c-5):
        m.prop(casting("bridge_rail"), (u, start, WALK), solid=0)
        for y in (-178, -111):
            m.trim((u-4, y-4, WALK), (u+4, y+4, 73), STEEL)
        # The walking hull follows the pipe. It stops at the top of the
        # handrail and leaves the open structure clear to sight and shots.
        for y0, y1, z0, z1 in ((-413, start, WALK, WALK), (start, lower, WALK, mid),
                               (lower, upper, mid, mid), (upper, 117, mid, DECK),
                               (117, 127, DECK, DECK)):
            edge = [(y0, z0), (y1, z1), (y1, z1+42), (y0, z0+42)]
            m.detail.append(m.prism("yz", edge, u-1.5, u+1.5, "tools/toolsclip"))
    m.finish()


# The expansion joints are centred over two piers, never on a stair.
JOINTS = ((-1265, -1255), (478, 490))
DRAINS = ((-1324, -1280), (-796, -752), (418, 462), (1257, 1301))


def roadbed(m):
    """Two lanes cast in one slab. Partition the wearing course around
    the bearings, paint and drains instead of stacking surfaces.
    """
    bed = DECK-3
    # The 033a field spans 512 texels. Its far edges meet the
    # asphalt ends of the two 256-texel shoulders. The opposite ends
    # of those sheets depict rust and grit. Keep their wrap seam
    # inside the kerbs and away from the road, including mip filtering.
    def lane(suffix, datum, span, pixels, inset):
        u = span / pixels
        return Surface("concrete/concretefloor033"+suffix, u, .30,
                       (datum/u + inset) % (512 if suffix == "a" else 256), 0, rotate=True)
    south = lane("b", 206, 71, 248, 4)
    road = lane("a", 346, 140, 512, 0)
    north = lane("c", 346, 71, 248, -4)
    steel = Surface(STEEL, .23, .23, rotate=True)
    rubber = Surface(IRON, .33, .33, rotate=True)
    grille = fit("metal/metalgrate017a", 128, 32)

    def skin(x0, x1, y0, y1, tex, edge=ND):
        m.trim((x0, y0, bed), (x1, y1, DECK), sides(edge, top=tex), 32)

    def stretch(x0, x1):
        marks = []
        for i in range(-10, 10):
            a, c = max(x0, i*153-31), min(x1, i*153+31)
            if a < c:
                marks.append((a, c))
        for y0, y1 in ((206, 274), (280, 346)):
            skin(x0, x1, y0, y1, road)
        paving(m, x0, x1, marks, 274, 280, bed, DECK, road, along_x=True)
        skin(x0, x1, 117, 135, BASE, BASE)
        skin(x0, x1, 417, 436, BASE, BASE)
        for lo, hi, y, tex in ((135, 206, 136, south), (346, 417, 405, north)):
            left = x0
            for a, c in DRAINS:
                if x0 <= a < c <= x1:
                    skin(left, a, lo, hi, tex, BASE)
                    skin(a, c, lo, y, tex, BASE)
                    skin(a, c, y, y+11, grille)
                    skin(a, c, y+11, hi, tex, BASE)
                    left = c
            skin(left, x1, lo, hi, tex, BASE)
    x = WEST
    for lo, hi in JOINTS:
        stretch(x, lo)
        for a, b, mat in ((lo, lo+3, steel), (lo+3, hi-3, rubber), (hi-3, hi, steel)):
            skin(a, b, 117, 436, mat, BASE)
        x = hi
    stretch(x, 1511)
    skin(1511, 1521, 117, 135, BASE, BASE)
    skin(1511, 1521, 135, 143, south, BASE)
    skin(1511, 1521, 143, 408, stop_line((1511, 143), (1521, 408)))
    skin(1511, 1521, 408, 417, north, BASE)
    skin(1511, 1521, 417, 436, BASE, BASE)
    stretch(1521, EAST)
    m.finish()


def bridge(m):
    b, t = m.structural, m.trim
    # A post-war flyover carried traffic away from the tram interchange.
    # The kerb, balusters and the lamp shelters expose the thickness of
    # its slab. The horizontal world mass also cuts the sight line above.
    b((WEST, 117, 202), (EAST, 436, DECK-3), sides(BASE, top=ND))
    roadbed(m)
    for y in (122, 424):
        t((WEST, y-11, 199), (EAST, y+10, 218), CONC, 32)
        t((WEST, y-11, 218), (EAST, y+10, 225), STEEL, 32)
    for y in (164, 236, 315, 388):
        t((WEST, y-6, 193), (EAST, y+6, 202), BASE, 32)
    # Bracketed piers support the longest clear span across the plaza.
    for x in SUPPORTS:
        b((x-32, 200, WALK), (x+32, 340, 182), CONC)
        t((x-42, 190, WALK), (x+42, 350, 3), BASE)
        t((x-46, 187, 3), (x+46, 353, 9), GRANITE)
        t((x-74, 161, 169), (x+74, 384, 194), BASE)
        for s in (-1, 1):
            m.detail.append(m.prism("xz", [(x+s*30, 118), (x+s*69, 169),
                                            (x+s*30, 169)], 206, 333, CONC))
        t((x-66, 167, 194), (x+66, 378, 202), STEEL)
        m.finish()
    # Railings stop before each stair. No hard cut just above eye height.
    for y, gaps in ((125, ((-735, -611), (1065, 1189))), (427, ())):
        prev = WEST
        for lo, hi in (*gaps, (EAST, EAST+1)):
            if lo > prev:
                t((prev, y-10, DECK), (lo, y+10, DECK+10), BASE)
                rail(m, "x", prev+2, lo-2, y, DECK+10, posts=(lo-prev)//102+1, wood=False)
            prev = hi
        m.finish()
    control(m, DECK)
    ramp(m, DECK)
    m.finish()
    # Both staircases rise from pedestrian refuges on the south side of
    # the viaduct. The side nearest the kiosk has a clear line to the door.
    for x in VIADUCT_STAIRS:
        flyover_steps(m, x)
    for x in LAMPS:
        m.prop(NINE+"light_industrialbell01_on", (x, 277, 202), solid=0)
        m.lamp((x, 277, 137), WARM if x < 500 else PUBLIC, 144 if x == -495 else 132, 292)
    for x in PARAPET:
        m.prop(NINE+"lamppost03a_off", (x, 413, DECK), 180, solid=0)
    m.finish()

NEWS_STAND = (NEWS[0], NEWS[1]-44, WALK+5)
OLD_METAL = "metal/metalwall077a"
def kiosk(m):
    """Messages waiting for people without an address to give the postman."""
    x, y = NEWS
    e = Elevation(m, (x, y, WALK), "north")
    from news_stand import counter
    counter(m,(x,y,WALK))
    b = e.band
    # The east wall faces the tram shelter. A pocket door opens sideways,
    # leaving floor space between the sleeping mat and the service hatch.
    for a, c in ((-143, -126), (-54, -38)):
        b(-96, -87, a, c, 13, 116, TIN, world=True)
        b(-96, -87, a, c, 0, 13, IRON, world=True)
    b(-96, -87, -122, -58, 94, 116, TIN, world=True)
    for d in (-126, -58):
        b(-96, -87, d, d+4, 0, 116, NAVY, world=True)
    # Rebate the shutter into the two jambs. On the track it passes
    # clear of the frame with three units of cover on either edge.
    b(-102, -96, -127, 4, 96, 101, STEEL)
    b(-98, -87, -122, -58, 0, 2, IRON)
    b(-97, -96, -126, -122, 2, 96, NAVY)
    b(-97, -96, -58, -54, 2, 96, NAVY)
    board = sides(TIMBER, east=fitted_panel("wood/wooddoor038a"))
    door = [m.brush((x+97, y-125, WALK+2), (x+101, y-55, WALK+96), board)]
    for z in (4, 91):
        door.append(m.brush((x+101, y-125, WALK+z), (x+103, y-55, WALK+z+3), STEEL))
    # Leave the trailing stile accessible inside the stand. The leaf
    # slides 54 units, leaving a 51-unit clear passage. Both grips
    # stay clear of the jambs throughout the stroke.
    m.entity("func_door", (x+99, y-90, WALK+49), targetname="sq_news_door",
             children=door, speed=75, lip=16, wait=-1, dmg=0, movedir="0 90 0",
             spawnflags=32+256+2048+65536, locked_sound=2,
             rpm_lock_level=25, rpm_lock_owner="c27_lev",
             noise1="doors/wood_move1.wav", noise2="doors/wood_stop1.wav")
    m.prop(casting("pocket_pull"), (x+99, y-117, WALK+44), solid=0,
           kind="dynamic_override", parentname="sq_news_door", DisableBoneFollowers=1)
    # The boards nearest the back wall take the mattress off the cold stone.
    b(41, 85, -134, -51, 0, 3, TIMBER)
    m.prop("props_c17/furnituremattress001a", (x-63, y-92, WALK+6.2), 0,
           kind="dynamic_override", solid=0, DisableBoneFollowers=1)
    # Worn sorting stand. The old locked boxes still take official post.
    # Letters without an address stay within Lev's reach in the open rack.
    # The shelves are sawn from long boards. Align the grain with their
    # span, including the narrow front edges above and below the boxes.
    shelf = Surface(WOOD,.18,.19,rotate=True)
    b(-39, 39, -143, -123, 39, 43, shelf)
    for a in (-37, 33):
        b(a, a+4, -143, -124, 0, 39, IRON)
    m.prop(casting("sorting_frame"), (x, y-143, WALK+43), solid=0,
           fademindist=530, fademaxdist=806)
    # The rack itself takes the use trace. There is no invisible button
    # covering the window or the player path behind the counter.
    boxes = m.brush((x-36, y-143, WALK+75), (x+36, y-128, WALK+93),
                    e.front(fit("props/mailboxwood01a", 512, 128), TIMBER), 8)
    m.entity("func_button", (x, y-135, WALK+84), targetname="sq_letter_boxes",
             children=[boxes], spawnflags=1025, wait=.4, sounds=3)
    b(-38, 38, -143, -125, 93, 95, shelf)
    # Two little wall cabinets flank the case, not one shelf running
    # through the locked boxes or across the customer's pillow.
    b(-86, -39, -143, -126, 55, 58, shelf)
    b(-86, -39, -143, -126, 79, 82, shelf)
    b(39, 86, -143, -126, 75, 78, shelf)
    for u in (-81, -44, 44, 81):
        z = 75 if u > 0 else 55
        b(u-1, u+1, -143, -141, z-12, z, IRON)
        m.girder("yz", (y-142, WALK+z-11), (y-128, WALK+z-1), x-u-1, x-u+1, 1.5, IRON)
    # These stock models have physics data and disallow prop_static.
    # Pin the files and the till. Nothing loose should block the serving
    # hatch or fall through the no-collision paperwork.
    def fixture(model, origin, yaw, fade=415):
        m.prop(model, origin, yaw, kind="dynamic_override", solid=0,
               DisableBoneFollowers=1, disableshadows=1,
               fademindist=fade, fademaxdist=fade+160)
    for i, book in enumerate(("graylabel01a", "graylabel01a", "greenlabel", "graylabel01b")):
        fixture("props_lab/binder"+book, (x+47+i*3.6, y-134, WALK+58), 90)
    # The last few issues are no longer for sale. The till is turned
    # towards the clerk. Keep the centre of the hatch clear for Use.
    fixture(NINE+"paper01", (x-62, y-134, WALK+79.6), 180)
    fixture(NINE+"cashregister01a", (x-31, y-2, WALK+55.2), 90, 690)
    fixture("props_lab/desklamp01", (x+33, y-8, WALK+52), -146, 610)
    fixture("props_lab/clipboard", (x+17, y+2, WALK+43.04), 196, 330)
    m.prop(NINE+"chair_stool01a", (x+52, y-39, WALK-2.2), 90, kind="dynamic_override")
    m.prop(NINE+"light_domelight02_on", (x, y-82, WALK+116), solid=0)
    m.lamp((x+13, y-74, WALK+81), WARM, 28, 122)
    m.lamp((x+31, y+19, WALK+71), NEUTRAL, 21, 128)
    m.node(x, y-67, WALK+5, zone="news_counter")
    m.finish()
    # Street furniture from the old municipal queue. The top rail is
    # 40 units above grade. The back fold sits on it between the posts.
    for dx in (-88, 97):
        m.prop(NINE+"handrail04_medium", (x+dx, y+104, WALK+20), 90)
    m.prop("city27/rail_sock", (x-72, y+104, WALK+38.04), solid=0, disableshadows=1,
           fademindist=880, fademaxdist=1230)
    m.prop(POST+"benchoutdoor01a", (x+10, y-189, WALK+12), 90)
    m.prop(POST+"trashcan_indoor001b", (x+82, y-193, WALK+20))
    m.finish()

FOREMAN = (581, 422, WALK+4)


def dock(m):
    """A low mail platform fills the north-east bay under the flyover."""
    t, b = m.trim, m.structural
    # Hand carts reach the shelter along a concrete ramp. Steps face
    # the station. A missing third cart is the reason Ivo needs a runner.
    b((735, 318, LANE), (989, 488, -14), sides(BASE, top=GRANITE))
    for i in range(4):
        edge = 488+14*i
        t((751, edge, LANE), (862, edge+14, -21-7*i), sides(BASE, top=CURB), 8)
    m.detail.append(m.prism("xz", [(617, LANE), (735, LANE),
                                   (735, -14), (617, WALK)], 349, 457, CONC))
    for x in (751, 969):
        t((x-4, 315, -15), (x+4, 323, 106), STEEL)
    t((743, 313, 105), (978, 327, 119), IRON)
    enamel(m, "mail", (858, 329, 111), "north", 131, 27, thickness=4)
    enamel(m, "collection", (858, 311, 111), "south", 125, 25, thickness=3)
    mail_van(m, "sq", 844, 179, LANE, parked=True)
    platform(m, "square", "mail", 180)
    m.prop("props_junk/pushcart01a", (785, 407, 20), -81, kind="dynamic_override")
    m.prop("props_junk/pushcart01a", (897, 398, 20), -90, kind="dynamic_override")
    m.prop("props_junk/cardboard_box001a", (895, 405, 16), 2, kind="dynamic_override")
    m.prop("props_junk/cardboard_box002a", (924, 468, 0), -19, kind="physics",
           name="sq_mail_sack", spawnflags=256)
    m.prop(NINE+"light_cagelight01_on", (486, 340, 94), 90, solid=0)
    m.lamp((487, 401, 71), PUBLIC, 52, 184)
    m.finish()


def lines(m):
    # Tramway catenary, tensioned across both tracks on surviving poles.
    def anchor(at, key, other, slack=17):
        m.entity("move_rope" if other else "keyframe_rope", at, targetname=key,
                 NextKey=other, Slack=slack, Subdiv=2, MoveSpeed=64, Dangling=0, Breakable=0,
                 Type=0, RopeMaterial="cable/cable", Width=1, TextureScale=1,
                 PositionInterpolator=2, Collide=0, Barbed=0)
    for j, y in enumerate((-1219, -1053), start=1):
        anchor((-2090, y, 194), f"sq_shed_{j}", f"sq_w0_{j}", 0)
    for i, x in enumerate((-1932, -913, 418, 1527)):
        for sign in (-1, 1):
            y = -1136+sign*281
            a = x-5
            m.trim((a-8, y-8, WALK), (a+8, y+8, 9), BASE)
            m.trim((a-4, y-4, 8), (a+4, y+4, 243), STEEL)
            m.trim((a-7, y-7, 226), (a+7, y+7, 234), IRON)
        for j, y in enumerate((-1417, -1219, -1053, -855)):
            key = f"sq_b{i}_{j}"
            at = (x-5, y, 230 if j in (0, 3) else 199)
            anchor(at, key, f"sq_b{i}_{j+1}" if j != 3 else "", 6)
            if j in (1, 2):
                other = f"sq_w{i+1}_{j}" if i < 3 else ""
                # Hold the contact wire directly on the shoe under load.
                if i == 0 and y == CAR[1]:
                    anchor((CAR[0], y, CAR[2]+PICKUP_Z), "sq_shoe", other, 0)
                    other = "sq_shoe"
                anchor((x-5, y, 194), f"sq_w{i}_{j}", other, 0 if other == "sq_shoe" else 8)
                m.trim((x-7, y-6, 191), (x-3, y+6, 202), IRON)
    feed_wires(m, anchor)
    # The old street lamps hang from the span poles, on the pavement
    # side of each trolley wire. Leave a dark gap over the zebra.
    for tag, x0, x1, x, y, tone, power in (
            ("cab", -1937, -918, -1323, -1417, WARM, 98),
            ("post", 413, 1522, 1250, -855, PUBLIC, 81)):
        a, b, c = ("sq_lantern_"+tag+"_"+str(i) for i in range(3))
        anchor((x0, y, 221), a, b, 2)
        anchor((x, y, 177), b, c, 2)
        anchor((x1, y, 221), c, "", 2)
        m.trim((x-3, y-3, 159), (x+3, y+3, 182), IRON)
        m.trim((x-5, y-5, 174), (x+5, y+5, 180), STEEL)
        m.prop("props_c17/lamp_bell_on", (x, y, 159), solid=0)
        m.lamp((x, y, 139), tone, power, 286)
    m.finish()


def initial_paths(m):
    for x in (-287, 0, 282):
        m.node(x, 918, 6)
    for sign in (-1, 1):
        for x, y, z in ((481, 850, 4), (727, 854, 4), (941, 831, 4),
                        (1034, 825, -12), (1128, 824, WALK+4), (1324, 783, WALK+4),
                        (1169, 604, WALK+4)):
            m.node(sign*x, y, z)
    for y, z in ((791, 4), (711, -17), (628, WALK+5)):
        m.node(0, y, z)
    from terez_bays import TREE_WALK
    for x in (-508, -222, 76, 301, 557):
        for y in (550, 301, 72, -82, -548, -788):
            if ((x == 557 and y == 301) or (x > 200 and y == -548)
                    or (x == 301 and y == 301)):
                # The issue lane has its own links and a turning space
                # clear of the two ends of the metal railing.
                continue
            px,py = TREE_WALK[0] if (x,y)==(301,-82) else (x,y)
            m.node(px, py, WALK+5)
    # The pedestrian lane, waiting bay and service door are on distinct
    # sides of two glass panels and the shuttered fare office.
    for x, y in ((209, -538), (378, -457), (374, -573), (378, -650),
                 (459, -736), (624, -553), (639, -697)):
        m.node(x, y, WALK+5)
    m.node(-365, -166, WALK+5)
    m.node(-547, -236, WALK+5)
    m.node(-542, -386, WALK+5)
    for y in (-233, -432):
        for x in (-91, TREE_WALK[2][0], 553):
            m.node(x, y, WALK+5)
    m.node(591, 425, WALK+5)
    m.node(703, 168, LANE+6)
    m.node(728, 26, LANE+6)
    m.node(743, 548, LANE+7)
    for x in VIADUCT_STAIRS:
        m.node(x, -446, WALK+8)
        for y, h in ((-353, -6), (-258, 55), (-145, 93), (-14, 150), (81, 206)):
            m.node(x, y, h+9)
        m.node(x, 190, DECK+6)
    # Stay east of the welded barrier at x=-1664. There is no walkable
    # route back from the wreck on the other side.
    for x in range(-1446, 1750, 250):
        m.node(x, 269, DECK+7)
    for x in (-1512, -1064, -660, -397, -125, 112, 430, 917, 1245, 1489):
        for y in (-1443, -1024):
            m.node(x, y, WALK+5)
    for y in (-1498, -1710, -1902, -2086):
        m.node(0, y, LANE+5)
    m.node(112, -2076, LANE+6)


def setting(m):
    m.entity("info_player_start", (0, STEP-118, 6), angles="0 270 0")
    m.entity("light_environment", (31, 788, 385), angles="0 142 0", pitch=-47,
             _light="255 226 181 552", _ambient="170 196 231 137", _lightHDR="-1 -1 -1 1",
             _ambientHDR="-1 -1 -1 1", _lightscaleHDR=1, _AmbientScaleHDR=1, SunSpreadAngle=3)
    m.entity("env_fog_controller", (61, 733, 147), fogenable=1, fogstart=636, fogend=5270,
             fogmaxdensity=.65, fogcolor="153 174 186", fogcolor2="202 207 205",
             use_angles=1, angles="0 142 0", farz=9520, spawnflags=1)
    m.entity("env_tonemap_controller", (86, 785, 298), targetname="city_tone")
    for x, y, z in ((0, 904, 64), (210, 218, 32), (-179, -481, 33), (381, -554, 18),
                    (80, -1204, 37), (42, 278, 299),
                    # The tram lanes pass two recessed shop fronts.
                    (-1412, -1484, 24), (1350, -1384, 24)):
        m.entity("env_cubemap", (x, y, z), cubemapsize=0)
    m.entity("env_soundscape", (-22, -494, 61), soundscape="d1_trainstation.Plaza", radius=4200)
    skyline(m, city_north=-2208)


def station_square():
    m = District("sky_day01_04")
    perimeter(m)
    streets(m)
    terminal(m)
    bridge(m)
    from terez_bays import arcade as cab_rank
    cab_rank(m, WALK)
    kiosk(m)
    dock(m)
    repair(m, WALK, LANE)
    interchange(m, WALK)
    gardens(m, WALK)
    exchange(m, WALK)
    lines(m)
    motor_car(m)
    shed(m, LANE)
    throat(m, LANE)
    tramway_returns(m, LANE)
    initial_paths(m)
    setting(m)
    return m
