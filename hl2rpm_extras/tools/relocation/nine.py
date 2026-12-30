"""Canal Nine. The upper footbridge and the pipe walk share the same reach.

North is the station. The water board's intake follows the low quay to
the east. Paired flights descend from the street to the old towpaths.
The drain is still chest deep and has a way out on each bank.
"""
from __future__ import annotations

from architecture import District, ND, SKY, CLIP, Surface, fit, fitted_panel, sides, out, vec
from civic import rail, stairs, enamel, skyline
from doorways import atlas, portal
from foundry import path
from hall import head, segment as arch_point
from facades import Elevation, PITCH, SEAM, TIN, COPPER, BT, bay
from railway import (STONE, ASHLAR, RUBBLE, CORNICE, LIME, BRICK, IRON, STEEL, ZINC,
                     NAVY, GRANITE, SLABS, TILES, CONC, BASE, CMU, TIMBER, CURB,
                     PUBLIC, WARM, NEUTRAL, TRIM)

CITY = "props_c17/"
DOCK = "props_docks/"
PORT = "props_canal/"
WASTE = "props_wasteland/"
POST = "props_trainstation/"
RED = "brick/brickwall014a"
SOOT = "brick/brickwall031a"
CEMENT = "concrete/concretefloor011a"
SETS = "brick/brickfloor001a"
DRAIN = "concrete/concretefloor038a"
MESH = "metal/metalgrate013a"
TREAD = "metal/metalfloor007a"
OXIDE = "metal/metalwall032a"
LAMP = (236, 183, 112)
BANK, LOW, WATER, BED = -48, -176, -236, -296
EDGE, BANK_EDGE, END = 320, 480, 2496
NORTH, SOUTH = 1840, -1808
BRIDGE, PIPE = 440, -1440


def segment(sign, a, b):
    return (a, b) if sign > 0 else (-b, -a)


def basin(m):
    b, t = m.structural, m.trim
    # One coplanar water surface. Only the upper face is water and the
    # bed continues under the lower landing blocks. The waterline falls
    # halfway up a riser, never on any of the granite treads.
    b((-END, SOUTH, BED-48), (END, NORTH, BED), sides(top=Surface("nature/gravelfloor001a", .33, .33)), 32)
    b((-END, -EDGE, BED), (END, EDGE, WATER), sides(top="nature/water_riverbed02"), 32)
    b((-END-24, SOUTH-24, 1232), (END+24, NORTH+24, 1256), SKY, 64)
    for sign in (-1, 1):
        a, c = segment(sign, END, END+24)
        b((a, SOUTH, BED-48), (c, NORTH, 1232), SKY, 64)
        y = NORTH if sign > 0 else SOUTH-24
        b((-END-24, y, BED-48), (END+24, y+24, 1232), SKY, 64)
        lo, hi = segment(sign, EDGE, BANK_EDGE)
        b((-END, lo, BED), (END, hi, LOW), sides(BASE, top=SLABS), 24)
        lo, hi = segment(sign, BANK_EDGE, NORTH if sign > 0 else -SOUTH)
        surface = sides(BRICK, top=Surface(SETS,.31,.31) if sign < 0 else Surface(DRAIN,.43,.43))
        if sign < 0:
            b((-END, lo, BED), (END, hi, BANK), surface, 24)
        else:
            # A real rebate below street level, with a 12 HU stone lintel.
            b((-END, lo, BED), (1432, hi, BANK), surface, 24)
            b((1432, lo+10, BED), (1576, hi, BANK), surface, 24)
            b((1576, lo, BED), (END, hi, BANK), surface, 24)
            b((1432, lo, BANK-12), (1576, lo+10, BANK), surface, 24)
        lo, hi = segment(sign, EDGE-4, EDGE+13)
        t((-2096, lo, LOW-18), (2096, hi, LOW+1), GRANITE)
        lo, hi = segment(sign, BANK_EDGE-5, BANK_EDGE+9)
        lip0, lip1 = segment(sign, BANK_EDGE-7, BANK_EDGE+25)
        # The coping follows the upper bank. A break over the intake
        # ends at the stone jambs (1433..1575). The shallow tail beds
        # inside masonry so VBSP won't bisect the diagonal stair webs
        # with the back of the coping on the structural bank plane.
        for x0, x1 in ([(-2152, 1433), (1575, 2152)] if sign > 0 else [(-2152, 2152)]):
            t((x0, lo, BANK-26), (x1, hi, BANK-9), ASHLAR)
            t((x0, lip0, BANK-9), (x1, lip1, BANK+1.5), STONE)
        lo, hi = segment(sign, 472, 480)
        for x0, x1 in ([(-2120, 1432), (1576, 2120)] if sign > 0 else [(-2120, 2120)]):
            t((x0, lo, LOW), (x1, hi, LOW+21), BASE)
        # Tie rings and the surviving cleats mark the working side.
        for x in ((-1759, -353, 693, 1811) if sign > 0 else (-1675, -527, 205, 1685)):
            m.prop("props_borealis/mooring_cleat01", (x, 336*sign, LOW+1), 90)
        m.finish()

    m.entity("water_lod_control", (133, 593, 34), cheapwaterstartdistance=380, cheapwaterenddistance=970)
    # Keep characters out of the two flood gates. Metal bars and the
    # plant doors conceal both ends of the wet brush beyond the piers.
    for sign in (-1, 1):
        lo, hi = segment(sign, 2336, END)
        b((lo, -EDGE, BED), (hi, EDGE, -81), SOOT, 32)
        lo, hi = segment(sign, 2136, END)
        b((lo, -784, -81), (hi, 784, 74), BRICK, 32)
        for bank in (-1, 1):
            y0, y1 = segment(bank, 291, BANK_EDGE)
            b((lo, y0, LOW), (hi, y1, -81), BASE, 24)
        lo, hi = segment(sign, 2102, 2142)
        t((lo, -800, 57), (hi, 800, 80), CORNICE)
        lo, hi = segment(sign, 2111, 2137)
        t((lo, -792, 80), (hi, 792, 122), RUBBLE)
        t((lo-4, -797, 122), (hi+4, 797, 130), ASHLAR)
        # The old road ends in a pair of segmental arches. Water stains
        # and a collar under the coping give the openings real thickness.
        lo, hi = segment(sign, 2096, 2280)
        b((lo, -25, BED), (hi, 25, -68), RUBBLE)
        for j in (-1, 1):
            y0, y1 = segment(j, 273, 325)
            t((lo, y0, BED), (hi, y1, -78), RUBBLE)
            for y in (j*87, j*211):
                m.prop(PORT+"canal_bars002", (sign*2196, y, -143), solid=0)
                m.prop(PORT+"canal_bars002", (sign*2196, y, -256), solid=0)
            for k in range(6):
                p, q = (arch(149*j, -127, 124, 43, n, 6) for n in (k, k+1))
                m.detail.append(m.prism("yz", (p, q, (q[0], -80), (p[0], -80)), lo, hi, RED, 24))
        x0, x1 = segment(sign, 2188, 2200)
        t((x0, -EDGE, BED), (x1, EDGE, -80), CLIP)
        m.finish()


def arch(mid, bottom, radius, rise, step, count):
    import math
    angle = math.pi * (step/count-0.5)
    return round(mid + radius*math.sin(angle)), round(bottom + rise*math.cos(angle))


def footbridge(m):
    x = BRIDGE
    b, t = m.structural, m.trim
    # Original canal truss, with bearing shoes on each wall. Its MDL
    # origin is at the bottom of the arch, 188 below the upper chord.
    # The walk surface, guardrails and collisions are separate.
    m.prop(PORT+"canal_bridge03a", (x, 0, -246), 90, solid=0)
    b((x-104, -BANK_EDGE, -63), (x+104, BANK_EDGE, BANK),
      sides(IRON, top=Surface(TIMBER, .24, .24, rotate=True)))
    for side in (-1, 1):
        a, c = segment(side, EDGE-11, EDGE+17)
        for u in (-83, 83):
            t((x+u-23, a, BED), (x+u+23, c, -63), RUBBLE)
            t((x+u-25, a-2, -94), (x+u+25, c+2, -79), ASHLAR)
        a, c = segment(side, EDGE, BANK_EDGE)
        for u in (-87, 87):
            t((x+u-6, a, -81), (x+u+6, c, -63), TRIM)
        # A fascia with cast gussets, the low quay passes underneath.
        near, far = segment(side, 460, 478)
        t((x-106, near, -71), (x+106, far, -63), TRIM)
        m.prop(CITY+"light_domelight02_on", (x, 406*side, -63), solid=0)
        m.lamp((x, 409*side, -89), WARM, 58, 185)
    # Fourteen original 64-inch platform balustrades per side. The
    # returns curl out past their last upright. Keep the two-unit gap
    # between castings, the end scroll lands against a stone terminal.
    for side in (-1,1):
        r = x+side*99
        t((r-5,-461,BANK),(r+5,461,BANK+4),IRON)
        for panel in range(14):
            m.prop(POST+"handrail_64decoration001a",(r,-429+66*panel,BANK+22.91),solid=0)
        # The eye can see between the uprights. The player cannot go
        # through them. The curb and terminal stay bullet-solid.
        t((r-1.5,-461,BANK+4),(r+1.5,461,BANK+42.1),CLIP)
        for y in (-473,473):
            t((r-12,y-12,BANK),(r+12,y+12,BANK+36),ASHLAR)
            t((r-13,y-13,BANK+36),(r+13,y+13,BANK+40),STONE)
        y = side*473
        m.prop(path("water_crook"),(r,y,BANK+40),180 if side>0 else 0,solid=0)
        t((r-4,y-4,BANK+40),(r+4,y+4,104),CLIP)
        m.prop(CITY+"light_industrialbell01_on",(x,y,140),solid=0)
        m.lamp((x,y,111),PUBLIC,224,388)
        m.finish()


def guard(m, y, runs):
    for a, b in runs:
        rail(m, "x", a, b, y, BANK, posts=max(2, 1+(b-a)//104), color=STEEL, wood=False)


def walks(m):
    t = m.trim
    guard(m, 497, ((-2132, -1006), (-853, 322), (556, 1261), (1404, 2132)))
    guard(m, -497, ((-2132, -997), (-831, 322), (556, 842), (1001, 2132)))
    for bank, start, end in ((1, -664, -888), (1, 1056, 1280),
                             (-1, -1192, -968), (-1, 1192, 968)):
        y0, y1 = segment(bank, 386, 478)
        stairs(m, "x", start, end, y0, y1, LOW, BANK, 16, decking=TREAD,
               handrail=381*bank, outer=True)
        for i in range(4):
            x = start+(end-start)*i/3
            z = LOW + 128*i/3
            u, v = segment(bank, 378, 386)
            t((x-2, u, z-3), (x+2, v, z+4), IRON)
        # The player hull is 72 high. Without this continuous return a
        # shoulder against the wall catches the underside of the coping
        # when the feet reach LOW+30, even though the centre line is clear.
        near, far = segment(bank, 470, 480)
        a, c = sorted((start, end))
        t((a-83, near, LOW), (c+83, far, BANK+1), CLIP)
        a, c = sorted((end, end + (99 if end > start else -99)))
        t((a, y0, BANK-11), (c, y1, BANK), sides(IRON, top=TREAD))
        for x in (a+9, c-9):
            t((x-3, y0, LOW), (x+3, y1, BANK-11), IRON)
        # Continue the top rail from the last stair post and turn it
        # around a single corner stanchion. The return clears the coping.
        r = a+3 if end == c else c-3
        # Bed the corner post on a shoe, outside the stair stringer.
        u, v = segment(bank, 378, 386)
        t((r-3, u, BANK-9), (r+3, v, BANK), IRON)
        rail(m, "x", end, r, bank*381, BANK+4, wood=False, shared_start=True)
        rail(m, "y", bank*381, bank*468, r, BANK+4, wood=False, shared_start=True)
        # The warm lamp is visible from the water, even looking back
        # from underneath the road arch.
        m.prop(CITY+"light_domelight02_on", ((a+c)/2, bank*430, BANK-11), solid=0)
        m.lamp(((a+c)/2, bank*385, BANK-43), LAMP, 64, 179)
        m.finish()
    # Masonry landing steps south of the market and below the intake.
    # The lowest step is below the waterline and level with the bed.
    for bank, start, end in ((1, 1622, 1442), (-1, -268, -88), (1, -1004, -1184)):
        a, c = segment(bank, 228, 320)
        # Solid granite steps, no hollow underside to trap a swimmer.
        run = (end-start)//15
        for i in range(15):
            x = start + run*i
            l, r = sorted((x, x+run))
            t((l, a, BED), (r, c, BED+(i+1)*8), sides(ASHLAR, top=GRANITE))
        ramp = [(start, BED), (end-run, LOW-2), (end-run, LOW), (start, BED+8)]
        m.detail.append(m.prism("xz", ramp, a, c, CLIP))
        # A runner can land in the water again before the turn. Give
        # each set of steps a real return with a waist-high end rail.
        outer = end + (120 if end > start else -120)
        l, r = sorted((end, outer))
        m.structural((l, a, BED), (r, c, LOW), sides(BASE, top=GRANITE))
        rail(m, "y", a+6, c-6, outer - (6 if end > start else -6),
             LOW, posts=3, color=STEEL, wood=False)
        # Two white paint marks are a rescue cue for the swimmer.
        for x in (l+10, r-15):
            t((x, a, LOW), (x+5, c, LOW+1), "metal/metalwall086a")
    m.finish()


def pipe_walk(m):
    # One gate at the dry end of the old steam line. The local shunt
    # releases it from either side. Its actual position is in the BSP
    # snapshot, so there is no script reissuing Open when the player returns.
    x = PIPE
    t = m.trim
    for a in (-48, 48):
        t((x+a-6, -325, -198), (x+a+6, 325, -180), STEEL)
    for y in (-256, -96, 96, 256):
        t((x-62, y-4, -202), (x+62, y+4, -181), IRON)
    for y in (-251, 251):
        for r in (-51, 51):
            t((x+r-5, y-6, BED), (x+r+5, y+6, -201), IRON)
    t((x-61, -EDGE, -181), (x+61, EDGE, LOW), sides(IRON, top=Surface(MESH, .19, .19)))
    for r in (-60, 60):
        rail(m, "y", -320, 320, x+r, LOW, posts=7, color=STEEL, wood=False)
    # Insulated main, octagonal in section. The couplings line up with
    # the supports. Two elbows dive into ducts under each coping.
    # No pipe or collar crosses the dry path along either bank.
    octagon = [(-15,-7), (-7,-15), (7,-15), (15,-7), (15,7), (7,15), (-7,15), (-15,7)]
    for dx, h in ((-81, -152), (-81, -187)):
        section = [(x+dx+u, h+v) for u, v in octagon]
        m.detail.append(m.prism("xz", section, -307, 307, ZINC, 16))
        for y in (-298, -96, 96, 298):
            collar = [(x+dx+u*1.2, h+v*1.2) for u, v in octagon]
            m.detail.append(m.prism("xz", collar, y-4, y+4, STEEL, 16))
    for bank in (-1, 1):
        a, c = segment(bank, 303, 323)
        t((x-106, a, BED), (x-60, c, LOW+48), IRON)
        t((x-110, a-1, LOW+48), (x-56, c+1, LOW+53), ZINC)
    for r in (-56, 56):
        t((x+r-4, 202, LOW-5), (x+r+4, 213, LOW+213), STEEL)
    t((x-66, 195, LOW+212), (x+66, 219, LOW+224), IRON)
    for r in (-45, 45):
        t((x+r-2, 212, -81), (x+r+2, 216, LOW+212), ZINC)
    m.prop(CITY+"light_cagelight02_on", (x, 219, 47), 90, solid=0)
    m.lamp((x, 242, 26), LAMP, 83, 245)
    m.finish()
    grille = [m.brush((x-52, 204, LOW), (x+52, 208, LOW+102),
              sides(IRON, north=Surface("metal/metalfence007a", .14, .14),
                    south=Surface("metal/metalfence007a", .14, .14)))]
    for h in (1, 41, 99):
        grille.append(m.brush((x-52, 201, LOW+h-2), (x+52, 211, LOW+h+3), STEEL))
    m.entity("func_door", (x, 206, LOW+50), children=grille, targetname="n9_shunt",
             speed=66, wait=-1, lip=-3, dmg=0, movedir="-90 0 0", spawnflags=0,
             noise1="Doors.Move8", noise2="Doors.FullOpen8")
    for i, side in enumerate((-1, 1)):
        y = 206 + side*14
        t((x+42, y-3, LOW+33), (x+58, y+3, LOW+61), IRON)
        y += side*5
        m.entity("func_button", (x+50, y, LOW+48), targetname=f"n9_switch{i}", spawnflags=1025,
                 wait=.7, sounds=3, children=[m.brush((x+44, y-2, LOW+40), (x+56, y+2, LOW+56),
                                                     "metal/metalwall004a")],
                 events=[out("OnPressed", "n9_shunt", "Open")])
    m.finish()


def converter(m):
    # The reverse of the traction substation at the far end of the
    # square. The island on the right is raised clear of the cart ruts.
    b, t = m.structural, m.trim
    y = 1270
    b((-312, 1690, BANK), (312, 1762, 192), RED, 24)
    b((-312, y, 168), (312, 1762, 357), RED, 32)
    for sign in (-1, 1):
        a, c = segment(sign, 180, 312)
        b((a, y, BANK), (c, 1690, 168), BRICK, 24)
        t((a-5, y-8, BANK), (c+5, y, 19), RUBBLE)
        t((a-11, y-14, 19), (c+11, y+4, 28), ASHLAR)
        t((a-4, y-6, 28), (c+4, y, 68), RED)
        t((a-6, y-10, 77), (c+6, y, 168), RED)
        t((a-13, y-17, 68), (c+13, y+6, 78), CORNICE)
        a, c = segment(sign, 151, 180)
        t((a, y, BANK), (c, 1683, BANK+9), GRANITE)
    head(m, 0, y, 180, 1, base=78, rise=66, width=18, outside=True, body=RED)
    for i in range(12):
        p, q = (arch_point(0, 78, 180, 66, j, 12) for j in (i, i+1))
        m.detail.append(m.prism("xz", (p, q, (q[0], 168), (p[0], 168)), y+22, 1690, CONC, 24))
    t((-316, y-14, 168), (316, y, 181), CORNICE)
    t((-318, y-17, 181), (318, y+6, 190), STONE)
    t((-180, 1673, BANK), (54, 1690, 106), sides(IRON, south=fit("metal/metaldoor032a")))
    t((-180, 1667, 106), (57, 1690, 127), IRON)
    t((-178, 1669, BANK), (52, 1673, BANK+6), STEEL)
    t((54, 1669, BANK), (78, 1690, 126), BASE)
    t((146, 1669, BANK), (180, 1690, 126), BASE)
    t((78, 1687, 63), (146, 1690, 126), BASE)
    portal(m, "nine", "towpath", "south", label="station", narrow=True, distance=126)
    m.prop(CITY+"light_cagelight01_on", (112, 1686, 99), -90, solid=0)
    m.lamp((112, 1649, 80), WARM, 95, 218)
    m.prop(CITY+"light_industrialbell01_on", (0, 1409, 143), solid=0)
    m.lamp((5, 1414, 105), PUBLIC, 126, 277)
    enamel(m, "station", (-245, 1251, 42), "south", 99, 23, thickness=14)
    enamel(m, "footway", (0, 1297, 109), "north", 124, 24, thickness=4)
    for x in (-51, 51):
        t((x-2, 1293, 118), (x+2, 1297, 149), STEEL)
    # Louvres, rather than flats, above the arch. The gantry stays
    # on this same axis when seen across the water.
    e = Elevation(m, (0, y, 0), "south")
    for x in (-226, -76, 76, 226):
        e.band(x-60, x+60, 0, 6, 196, 328, e.front(fit("brick/brickwall014b"), RED))
        e.band(x-57, x+57, 6, 15, 217, 224, CORNICE)
    for x in (-303, -151, 0, 151, 303):
        e.band(x-10, x+10, 0, 12, 189, 344, BRICK)
        e.band(x-14, x+14, 0, 18, 322, 337, CORNICE)
    e.band(-318, 318, -5, 19, 337, 349, ASHLAR)
    e.band(-321, 321, 0, 24, 349, 357, STONE)
    e.pitch(-320, 320, -503, 22, 357, 108, 175, COPPER, end=143)
    for x in (-83, 83):
        t((x-6, 1435, 434), (x+6, 1446, 551), STEEL)
        for h in (501, 541):
            t((x-18, 1430, h), (x+18, 1452, h+6), ZINC)
        t((x-2, 1439, 550), (x+2, 1443, 611), IRON)
    for x in (-83, 0):
        for z0, z1 in ((499, 541), (541, 499)):
            m.girder("xz", (x, z0), (x+83, z1), 1436, 1444, 5, STEEL)
    for z in (495, 538):
        t((-84, 1435, z), (84, 1446, z+6), STEEL)
    m.finish()


def stack(m, x, y, base):
    """The valve house used to run a stationary engine."""
    def ring(radius, z):
        r, s = radius, radius*.4
        return [(x+dx, y+dy, z) for dx, dy in
                ((r, s), (s, r), (-s, r), (-r, s), (-r, -s), (-s, -r), (s, -r), (r, -s))]

    def flue(z0, z1, r0, r1, material):
        a, c = ring(r0, base+z0), ring(r1, base+z1)
        faces = [a, c, *([a[i-1], a[i], c[i], c[i-1]] for i in range(8))]
        m.detail.append(m.polyhedron(faces, [ND, IRON]+[material]*8, 32))

    flue(0, 102, 87, 87, BRICK)
    flue(102, 119, 92, 92, CORNICE)
    flue(119, 706, 75, 45, SOOT)
    for i in (233, 359, 482, 603):
        r = round(75-30*(i-119)/587)+3
        flue(i, i+8, r, r, STEEL)
    flue(706, 719, 50, 52, RED)
    flue(719, 749, 51, 51, BRICK)
    flue(749, 759, 55, 55, ASHLAR)
    flue(759, 763, 44, 44, IRON)
    m.finish()


def headworks(m):
    # The older annex carries the street door. Beyond it the hall has
    # five arched bays below a clerestory. The intake follows the fourth
    # bay down to the foot of the retaining wall.
    t, b = m.trim, m.structural
    front = 682
    b((630, front, BANK), (1092, 1485, 272), RED, 24)
    b((1092, front, BANK), (1848, 1656, 365), SOOT, 24)
    b((630, 1485, BANK), (1092, 1656, 488), RED, 32)
    b((380, 1199, BANK), (630, 1656, 353), BRICK, 32)
    b((630, 1656, BANK), (1850, 1763, 268), RED, 32)
    t((1092, 676, BANK), (1848, front, BANK+31), RUBBLE)
    t((1092, 667, BANK+31), (1848, front, BANK+39), ASHLAR)
    for u in range(5):
        x = 1166+152*u
        t((x-64, 675, 8), (x+64, front, 222), sides(SOOT, south=bay("011d")))
        t((x-67, 664, 3), (x+67, front, 10), ASHLAR)
        t((x-48, 671, 97), (x+48, 675, 101), IRON)
        t((x-62, 675, 248), (x+62, front, 347), sides(BRICK, south=bay("011c")))
        t((x-43, 666, 262), (x+43, 675, 267), CORNICE)
    for x in range(1090, 1851, 152):
        t((x-12, 662, BANK), (x+12, 682, 355), RED)
        t((x-15, 654, BANK), (x+15, 678, 16), RUBBLE)
        t((x-17, 652, 16), (x+17, 679, 23), STONE)
        t((x-15, 658, 193), (x+15, 673, 207), ASHLAR)
        t((x-19, 651, 337), (x+19, 680, 350), CORNICE)
    hall = Elevation(m, (1092, front, 0), "south")
    hall.band(-8, 765, 0, 26, 224, 239, ASHLAR)
    hall.band(-12, 773, 0, 31, 239, 243, STONE)
    hall.band(-14, 771, -6, 32, 350, 367, CORNICE)
    hall.band(-17, 775, -6, 36, 365, 372, STEEL)
    hall.pitch(-20, 779, -995, 36, 372, 131, 208, SEAM, end=57)
    # Roof monitor above the pump trains. The flue is a skyline bearing
    # across both streets, the smaller vents sit under its silhouette.
    t((1260, 926, 501), (1672, 1302, 566), OXIDE, 32)
    t((1251, 915, 566), (1681, 1312, 576), STEEL)
    for x in (1330, 1466, 1602):
        t((x-62, 923, 506), (x+62, 928, 560), sides(IRON, south=fit(MESH, 256, 256)))
    stack(m, 846, 1563, 456)
    annex = Elevation(m, (630, front, 0), "south")
    annex.band(-11, 466, 0, 26, 109, 128, CORNICE)
    annex.band(-14, 469, 0, 31, 127, 134, STONE)
    annex.band(-11, 473, 0, 26, 253, 272, CORNICE)
    annex.pitch(-12, 467, -803, 31, 272, 106, 148, PITCH)
    for x in (715, 859, 1003):
        t((x-63, 676, 140), (x+63, 682, 251), sides(RED, south=bay("011c")))
        t((x-45, 669, 153), (x+45, 676, 157), STONE)
    for x in (637, 790, 932, 1080):
        t((x-9, 664, 134), (x+9, 682, 253), BRICK)
    t((630, 671, BANK), (888, 682, BANK+20), RUBBLE)
    t((645, 674, -13), (870, 682, 86), sides(RED, south=fit("brick/brickwall014b", repeats=2)))
    t((653, 668, -24), (872, 682, -13), STONE)
    for x in (638, 880, 1058):
        t((x-12, 662, BANK), (x+12, front, 110), BRICK)
        t((x-15, 656, BANK), (x+15, front, 4), RUBBLE)
    portal(m, "nine", "motor", "south", label="pumps", distance=97)
    # Wrought fan brackets and a shallow sheet metal rain hood.
    for x in (888, 1048):
        m.girder("yz", (678, 47), (592, 100), x-3, x+3, 6, IRON)
        t((x-5, 585, 97), (x+5, 682, 103), STEEL)
    t((872, 574, 103), (1064, 682, 109), SEAM)
    m.prop(CITY+"light_domelight02_on", (968, 624, 103), solid=0)
    m.lamp((968, 610, 81), NEUTRAL, 120, 237)
    m.finish()

    # A working side elevation, visible all the way from the converter.
    side = Elevation(m, (630, 1199, BANK), "west")
    for i in range(4):
        u = 67+i*128
        side.band(u-59, u+59, 0, 6, 37, 181, side.front(bay("011c"), RED))
        side.band(u-53, u+53, 6, 14, 53, 60, STONE)
        side.band(u-59, u+59, 0, 6, 203, 299, side.front(bay("011c"), RED))
        side.band(u-62, u-55, 0, 13, 31, 297, BRICK)
    side.band(-1, 524, 0, 18, 0, 33, RUBBLE)
    side.band(-4, 529, 0, 22, 181, 197, ASHLAR)
    side.band(-6, 537, 0, 25, 296, 320, CORNICE)
    side.pipes(14, 316)
    annex.pipes(19, 262)
    t((369, 1172, 336), (639, 1199, 353), STONE)
    t((369, 1193, 353), (388, 1661, 360), STEEL)
    enamel(m, "works", (496, 1187, 153), "south", 156, 156, thickness=12)
    for x in (395, 596):
        t((x-12, 1179, BANK), (x+12, 1199, 343), SOOT)
    # Main runs disappear into the pavement at the motor bay. The
    # gauges down on the towpath share their axis.
    for x in (1329, 1644):
        t((x-22, 615, BANK), (x+22, 668, BANK+8), IRON)
        t((x-15, 626, BANK), (x+15, 656, BANK+80), OXIDE)
        t((x-15, 626, BANK+65), (x+15, 682, BANK+95), OXIDE)
        for z in (BANK+16, BANK+59):
            t((x-18, 623, z-3), (x+18, 659, z+3), IRON)
        m.prop("props_pipes/valvewheel001", (x, 626, BANK+42), angles=(90, -90, 0), solid=0)
        t((x-22, 464, LOW), (x+22, 481, LOW+72), BRICK)
        m.prop("props_pipes/valve001", (x, 455, LOW+2), solid=0)
    for x in (1446, 1562):
        t((x-13, 467, LOW), (x+13, 489, -60), ASHLAR)
    t((1475, 473, -65), (1533, 488, -60), STEEL)
    t((1430, 461, -60), (1579, 480, BANK+1), STONE)
    portal(m, "nine", "grille", "south", narrow=True, distance=92)
    enamel(m, "intake", (1756, 470, -106), "south", 105, 25, thickness=10)
    m.prop(CITY+"light_cagelight02_on", (1566, 466, -80), -90, solid=0)
    m.lamp((1533, 430, -91), LAMP, 108, 221)
    m.finish()


FOOTWAY = BANK + 5


def residents_walk(m):
    """Old pavement along the canal tenement. The cut-down kerbs put
    the walking lines for the postern and meal queue in different bays.
    At the east end the kerb turns in toward the former carriage yard.
    """
    from math import cos, pi, sin
    t=m.trim
    edge="concrete/concretefloor039b"
    flag=Surface("concrete/concretefloor015a",.265625,.265625,sx=16,sy=134)
    upper=sides(edge,top=flag)
    # Keep the texture axes in world space. The two returns share the
    # joint under the heel of the radius. Do not project onto the road.
    t((-1389,-1397,BANK),(554,-1227,FOOTWAY),upper)
    t((554,-1397,BANK),(677,-1298,FOOTWAY),upper)
    def rim(t_):
        return (round(554+cos(t_)*123,3),round(-1298+sin(t_)*123,3))
    arc=[rim(i*pi/24) for i in range(13)]
    m.detail.append(m.prism("xy",[(554,-1298),*arc],BANK,FOOTWAY,flag,16,edge))
    # One course of stone turns the corner. Its sides do not run
    # through either the paving or the old delivery rail.
    outer=[(round(554+cos(i*pi/24)*134,3),round(-1298+sin(i*pi/24)*134,3)) for i in range(13)]
    for i in range(12):
        m.detail.append(m.prism("xy",[arc[i],outer[i],outer[i+1],arc[i+1]],BANK,FOOTWAY+.5,CURB))
    t((677,-1342,BANK),(688,-1298,FOOTWAY+.5),CURB)
    for a,b in ((-1389,-645),(-441,109),(312,554)):
        t((a,-1227,BANK),(b,-1175,FOOTWAY),upper)
        t((a,-1175,BANK),(b,-1164,FOOTWAY+.5),CURB)
    for a,b in ((-645,-441),(109,312)):
        run=[(-1227,BANK),(-1164,BANK),(-1227,FOOTWAY)]
        m.detail.append(m.prism("yz",run,a,b,edge,16,[edge,edge,flag]))
    m.finish()
    # An earlier tenant left a case by the end of the bench. The
    # laundry cart stands by the food window, away from both door arcs.
    m.prop(WASTE+"laundry_cart001",(-166,-1330,FOOTWAY+19.65),-7,kind="physics",spawnflags=1)
    m.prop("props_junk/bicycle01a",(-707,-1358,FOOTWAY+22.1),angles=(0,-3,7),
           solid=6,kind="physics",spawnflags=1)
    for x in (-931,412):
        m.prop(CITY+"bench01a",(x,-1355,FOOTWAY+19.45),90,kind="dynamic_override")
    m.prop(CITY+"suitcase001a",(-978,-1328,FOOTWAY+10.04),-12,kind="physics",spawnflags=1)
    m.prop(POST+"trashcan_indoor001b",(483,-1350,FOOTWAY+20.02),-17)
    m.prop("props_junk/garbage_bag001a",(494,-1328,FOOTWAY+5.27),28,kind="physics",spawnflags=1)
    for x,y,mark in ((-917,-1296,"decalstain008a"),(-1300,-1340,"trashdecal02a"),
                     (-699,-1339,"decalstain006a"),(-175,-1310,"decalstain005a"),
                     (478,-1334,"trashdecal01a"),(15,-1332,"decalstain009a")):
        m.entity("infodecal",(x,y,FOOTWAY+.47),texture="decals/"+mark)
    for x,y in ((-1578,-818),(-817,-818),(-118,-808),(1283,-827)):
        m.entity("infodecal",(x,y,BANK+.42),texture="decals/leaves_ground02")


def shop_flag(m,e,at,height,span,mark):
    """A double-sided blade readable along the kerb from the bridge.
    Bolts through the pilaster, not a flat sign pasted over the glass.
    """
    z=BANK+height
    x,y,_=e.p(at,0,0)
    tip=y+span+48
    m.trim((x-4,y+15,z+span/2-12),(x+4,y+29,z+span/2+12),IRON)
    m.trim((x-2,y+29,z+span/2+5),(x+2,tip+5,z+span/2+9),STEEL)
    m.girder("yz",(y+29,z+span/2-8),(y+43,z+span/2+5),x-1.6,x+1.6,3,IRON)
    for dy in (y+53,tip-5):
        m.trim((x-1.32,dy-1,z+span/2),(x+1.32,dy+1,z+span/2+5),IRON)
    if mark=="baltic":
        sign=fit("props/sign_cafe01a",256,256)
        m.trim((x-2,y+48,z-span/2),(x+2,tip,z+span/2),sides(IRON,east=sign,west=sign),8)
    else:
        enamel(m,mark,(x+2,(tip+y+48)/2,z),"east",span,span,back=True,thickness=4)


def crossing_gates(m,e,c,public):
    d=e.band
    # Deep stone pilasters on both sides of the former carriage door.
    for side in (-1,1):
        a,b=sorted((c+59*side,c+94*side))
        d(a,b,0,17,0,149,ASHLAR)
        d(a,b,17,24,0,29,RUBBLE)
        d(a+2,b-2,17,25,29,35,CORNICE)
        d(a+8,b-8,17,26,35,132,LIME)
        d(a+4,b-4,17,34,132,145,CORNICE)
    d(c-59,c+59,0,3,118,149,LIME)
    portal(m,"nine","canteen" if public else "stairc","north",
           label="bank_counter" if public else "bank_address")
    if public:
        # The projecting balcony keeps rain off the queue. The striped
        # blinds stop on the two adjacent shop windows, never the sign.
        e.sign("bank_meals",c+76,27.2,73,17.5,35,1.2)
        m.prop(CITY+"light_domelight02_on",e.p(c,24,149),solid=0)
        m.lamp(e.p(c,34,121),WARM,54,161)
    else:
        m.prop(path("bank_marquee"),e.p(c,0,0),180,solid=0)
        m.prop(CITY+"light_domelight02_on",e.p(c,51,143.8),solid=0)
        m.lamp(e.p(c,52,119),NEUTRAL,72,179)
        shop_flag(m,e,c+76,97,29,"bank_c")
    m.finish()


def closed_stair(m,e,c):
    """No handle or working reader. Old jambs, a new lock and a posting."""
    d=e.band
    d(c-94,c+94,0,5,0,149,e.front(bay("027i"),LIME))
    d(c-53,c+53,5,9,4,110,e.front(fitted_panel("metal/metaldoor005a"),STEEL))
    for s in (-1,1):
        u=c+s*57
        d(u-4,u+4,5,16,0,114,STONE)
        d(u-7,u+7,4,19,0,27,RUBBLE)
    d(c-62,c+62,5,15,110,118,CORNICE)
    d(c-66,c+66,5,19,118,122,LIME)
    for z,dz in ((24,7),(91,-6)):
        m.girder("xz",(-c-56,BANK+z),(-c+56,BANK+z+dz),-1386,-1381,9,TIMBER)
    # The Combine reader grips the two leaves. Leave both the
    # hinge and the registration order clear of the nailed timber.
    m.prop("props_combine/combine_lock01",e.p(c,13.7,59),90,solid=0)
    e.sign("bank_seal",c+27,9.74,60,20,30,.75)
    e.sign("bank_b",c-73,8,85,19,19,3.5)
    d(c+64,c+90,5,5.77,31,83,e.front(fit("props/paperposter003a",256,512),TIMBER))


def street_rooms(m,e):
    """Across the kerb the two cafe windows share a view into the
    first part of the mess hall. Only the glass and what is visible
    behind it live on this side of the transition. Playable services,
    actors and movable items belong to c27_landing.
    """
    d=e.band
    doors=atlas()["links"]["d_canteen"]["anchors"]
    dx,dy=(a-b for a,b in zip(doors["nine"],doors["landing"]))
    def dining(x,y,h):
        return x+dx,y+dy,h+FOOTWAY
    def fixed(model,at,yaw=0):
        m.prop(model,at,yaw,kind="dynamic_override",solid=0,
               DisableBoneFollowers=1,disableshadows=1,fademindist=812,fademaxdist=1196)
    def band(x0,x1,y0,y1,z0,z1,mat):
        m.trim(dining(x0,y0,z0),dining(x1,y1,z1),mat)
    paint="plaster/plasterwall017a"
    plaster=Surface("plaster/plasterwall024b",.28125,140/512,sy=FOOTWAY*512/140)
    milk=Surface("tile/tilewall006a",.1875,.1875,sy=FOOTWAY/.1875)
    tile=Surface("tile/tilefloor010a",.25,.25,sx=(-dx*4)%512,sy=(dy*4)%512)
    stucco=BT+"027a"
    # Keep the old structural volume above the first floor, including
    # the common wall behind the door. A single room runs behind it.
    d(-678,1390,-371,0,149,763,stucco,32,world=True)
    d(-678,1390,-396,-384,0,149,sides(stucco,north=plaster),16,world=True)
    for a,b in ((-1390,-111),(632,678)):
        d(-b,-a,-384,0,0,149,sides(stucco,east=plaster,west=plaster),16,world=True)
    d(-632,111,-384,0,0,5,sides(ASHLAR,top=tile),16,world=True)
    d(-632,111,-384,0,145,149,sides(ASHLAR,bottom=paint),16,world=True)
    for a,b in ((-111,-58),(98,318),(474,632)):
        d(-b,-a,-14,0,5,145,sides(stucco,south=paint),16,world=True)
    for x in (20,396):
        left,right=-x-78,-x+78
        d(left,right,-14,0,5,30,ASHLAR,16,world=True)
        d(left,right,-14,0,124,145,paint,16,world=True)
        d(left,right,-14,5,30,32,STEEL)
        # This stock material is two-sided. A second translucent face
        # at the back would darken the pane and reflect the street twice.
        glass=Surface("glass/glasswindowbreak070a",.31,.31)
        panel=m.brush((x-78,-1396,BANK+32),(x+78,-1394.5,BANK+124),
                      sides(ND,north=glass))
        m.entity("func_brush",children=[panel],solidity=2,spawnflags=2)
        for u in (-x-76,-x-26,-x+26,-x+76):
            d(u-1.74,u+1.74,1,14,32,124,IRON)
        d(left,right,-1,16,99,102,STEEL)
        d(left,right,-1,15,32,35,IRON)
        d(left,right,-1,15,120,124,IRON)
    # The tables, benches, queue rail and tray opening keep their
    # measured offsets from the door on both maps.
    for y in (540,316):
        fixed(WASTE+"cafeteria_table001a",dining(550,y,15.375))
        for x in (511,589):
            fixed(WASTE+"cafeteria_bench001a",dining(x,y,9.65))
    fixed("props_junk/garbage_coffeemug001a",dining(562,551,33.75),9)
    m.prop(path("wash_trays"),dining(550,522,30.7),7,solid=0)
    fixed("props_junk/garbage_milkcarton002a",dining(541,264,39.3),28)
    fixed("props_interiors/pot02a",dining(560,298,33.9),29)
    band(433,436,247,616,0,67,milk)
    band(433,438,247,616,67,70,STONE)
    band(434,437,359,427,73,113,sides(IRON,east=fit("glass/glasswindow008a",512,128)))
    band(433,439,355,433,70,73,TIMBER)
    band(434,435,456,506,71,131,sides(ND,east=fit("props/paperposter002b",256,512)))
    # The continuation of the staff passage falls into shadow. The
    # back of the aisle is dark behind the blue double doors.
    band(694,800,246,248,0,108,sides(IRON,north=fitted_panel("metal/metaldoor001a")))
    band(687,807,246,251,108,113,STEEL)
    band(524,574,246,247,45,110,sides(ND,north=fit("props/paperposter002b",256,512)))
    fixed(CITY+"furnitureradiator001a",dining(852,254,18.21),90)
    m.prop("props_silo/handrail_singlespan_128",dining(824,506,0),solid=0)
    # Staff return. A short side wall masks the view of the cold
    # cabinet. The pass lets the daylight into the scullery.
    band(981,997,246,526,0,40,milk)
    band(981,997,246,526,111,140,paint)
    band(981,997,526,616,0,94,milk)
    band(981,997,526,616,96,140,paint)
    for a,b in ((526,568),(604,616)):
        band(979,999,a,b,94,96,STONE)
    band(981,997,568,604,94,96,milk)
    band(980,981,568,604,42,114,sides(IRON,west=fit("props/paperposter003a",256,512)))
    band(969,1004,246,526,40,43,STEEL)
    band(974,1001,246,526,102,111,STEEL)
    for v in (450,523):
        band(974,1001,v-3,v+3,43,102,IRON)
    m.prop(path("wash_trays"),dining(989,487,43),solid=0)
    for v in (467,509):
        fixed("props_junk/garbage_coffeemug001a",dining(987,v,46),v)
    fixed(CITY+"metalpot001a",dining(989,268,49.875),106)
    m.prop(WASTE+"kitchen_fridge001a",dining(1144,570,0),180,solid=0)
    m.prop(WASTE+"kitchen_stove001a",dining(1150,368,0),180,solid=0)
    fixed(CITY+"metalpot001a",dining(1145,354,47.79),33)
    # The daylight over the table is much weaker than the lamp
    # behind the counter. Leave a break between the two pools.
    for x,y,hue,power,radius in ((550,434,WARM,73,265),(938,416,NEUTRAL,62,208)):
        m.prop(CITY+"lamp_bell_on",dining(x,y,123.43),solid=0)
        m.lamp(dining(x,y,101),hue,power,radius)
    m.entity("env_cubemap",(181,-1198,26),cubemapsize=0)
    m.finish()


def bank_pipes(m,e,u):
    """The three rolled lengths land on the cast shoe 23 HU up.
    Start underneath the zinc cap so there is no pipe above the hip.
    """
    for z,h in ((759,256),(503,256),(247,128)):
        m.prop(f"props_rooftop/gutter_pipe_{h}",e.p(u,18,z),180,solid=0)
        e.band(u-2,u+2,4,20,z-6,z-3,IRON)
    for h in (30,98,119):
        e.band(u-2,u+2,4,20,h-2,h+2,IRON)
    m.prop(path("bank_shoe"),e.p(u,18,23),180,solid=0)
    m.prop("props_rooftop/gutter_drain001",e.p(u,18,23),180,solid=0)


def shop_bay(m,e,c,i):
    d=e.band
    if i==6:
        # Fit each blind only up to the steel rebate. A split of the
        # same glass sheet under the mullion leaves a visible UV break.
        d(c-94,c+94,0,5,0,149,ASHLAR)
        for u in (c-52,c,c+52):
            l=u-(26 if u==c-52 else 24.25)
            r=u+(26 if u==c+52 else 24.25)
            d(l,r,5,11,32,124,e.front(fitted_panel("glass/glasswindow026a"),IRON))
        for u in (c-26,c+26):
            d(u-1.75,u+1.75,5,16,32,124,IRON)
    else:
        for u in (c-86,c+86):
            d(u-8,u+8,0,5,0,149,ASHLAR)
        d(c-78,c+78,0,5,0,30,ASHLAR)
        d(c-78,c+78,0,5,124,149,ASHLAR)
    d(c-94,c+94,5,16,0,27,RUBBLE)
    d(c-94,c+94,5,20,27,32,STONE)
    d(c-81,c+81,5,18,124,129,ZINC)
    for u in (c-83,c+83):
        d(u-5,u+5,4,19,32,149,CORNICE)
    if i!=6:
        m.prop(CITY+"awning001a",e.p(c,24,127),90,solid=0)
    else:
        # The rear of the serving counter is screened to the street.
        # Its canvas and frame went to the house. Rust lines remain.
        for u in (c-61,c+61):
            d(u-2,u+2,4,17,128,148,IRON)
        d(c-23,c+23,11,11.84,37,104,
          e.front(fit("props/paperposter003b",256,512),STEEL))
        d(c+30,c+74,11,11.76,39,103,
          e.front(fit("props/paperposter003a",256,512),STEEL))
    if i==9:
        shop_flag(m,e,c-83,105,48,"baltic")
    m.finish()


def landing_front(m):
    """Tenement datum. Two oriels flank C. The western end looks down
    the waterway. The eastern service block lost its turret above the
    ridge of the tram shed. Do not dress the blocked party walls.
    """
    west,east,y=-1390,678,-1402
    e=Elevation(m,(0,y,BANK),"north")
    d=e.band
    stucco=BT+"027a"
    street_rooms(m,e)
    for u0,u1 in ((-east,-302),(1014,-west)):
        d(u0,u1,0,8,160,765,stucco,32)
    for i in range(11):
        c=1296-188*i
        a,h=c-94,c+94
        depth=8 if i in (0,1,9,10) else 0
        if i==0:
            closed_stair(m,e,c)
        elif i in (4,8):
            crossing_gates(m,e,c,i==8)
        elif i in (6,7,9):
            shop_bay(m,e,c,i)
        else:
            d(a,h,0,6,0,149,e.front(bay("027b"),LIME))
            d(a,h,6,14,0,25,RUBBLE)
            d(a,h,6,18,25,31,ASHLAR)
            for u in (c-47,c+47):
                d(u-32,u+32,6,16,31,35,STONE)
                m.prop(path("bank_grille"),e.p(u,6,36),180,solid=0)
        if i in (3,5):
            # No second set of windows behind the shallow bow.
            d(a,h,0,5,164,575,Surface(stucco,.322,.322),24)
            m.prop(path("bank_oriel"),e.p(c,5,164),180,solid=0)
        for j,z in enumerate((164,301,438,575)):
            if i in (3,5) and j<3:
                continue
            if ((i in (0,4,8) and j<2) or (i in (1,9,10) and j==0)
                    or (i==4 and j==2)):
                d(a,h,depth,depth+5,z,z+137,Surface(stucco,.322,.322),24)
                m.prop(path("bank_balcony"),e.p(c,depth+4,z+1),180,solid=0)
                m.prop(path("bank_casement"),e.p(c,depth+5,z+1),180,solid=0)
                continue
            texture="027c" if j==0 else ("027b" if j==1 else "027n")
            d(a,h,depth,depth+5,z,z+137,e.front(bay(texture),stucco),24)
            if j<3:
                for u in (c-49,c+49):
                    d(u-36,u+36,depth+4,depth+12,z+19,z+23,LIME)
        d(a,h,depth,depth+6,712,750,e.front(bay("027k",h=128),stucco))
        if i%2==0:
            m.finish()
    # The upper cornice steps forward at the pavilions. Stop short
    # of the sweeps at the ends of each bowed balcony.
    for c in (1380,1019,451,-114,-308,-669):
        d(c-7,c+7,2,16,164,712,stucco)
        d(c-10,c+10,4,22,682,712,CORNICE)
        for z in (164,298,435,572):
            d(c-9,c+9,0,20,z,z+8,ASHLAR)
    for a,c in ((-693,-295),(-295,1009),(1009,1404)):
        off=7 if a!=-295 else 0
        d(a,c,-3,20+off,149,159,CORNICE)
        d(a,c,-3,27+off,159,164,STONE)
        d(a,c,0,17+off,706,713,STONE)
        d(a,c,-2,23+off,749,758,CORNICE)
        d(a,c,-2,29+off,758,766,ASHLAR)
        d(a,c,-2,33+off,766,770,STEEL)
    for c in (-647,-87,993):
        bank_pipes(m,e,c)
    e.pitch(-692,1404,-385,34,770,121,137,PITCH)
    e.pitch(-682,-296,-306,40,770,169,129,COPPER,end=128)
    d(-597,-380,-242,-111,885,909,SEAM)
    m.prop(path("bank_lantern"),e.p(1296,-45,830),180,solid=0)
    for c in (-291,521,690,1134):
        e.stack(c,-162,871,48,57,120)
    m.prop("props_rooftop/antenna02a",(-492,-1594,955),47,solid=0)
    residents_walk(m)
    m.finish()


def shed_roof(m, shed):
    """The carriage shed was built in the gap between the two blocks.

    The western house kept its kitchen flue when the sheds were added.
    Only windows with a sill above the new ridge can still open. Align
    the masonry courses with the two street elevations.
    """
    e = Elevation(m, (678, -1773, BANK), "east")
    b = e.band
    b(-2, 371, 0, 9, 705, 714, STONE)
    b(-2, 386, 0, 19, 749, 759, CORNICE)
    b(-2, 392, 0, 25, 758, 766, ASHLAR)
    b(-2, 394, 0, 29, 766, 770, STEEL)
    for lo, hi in ((4, 143), (174, 352)):
        for z, mat in ((438, "027b"), (575, "027n")):
            b(lo, hi, 0, 5, z, z+137, e.front(bay(mat), BT+"027a"), 24)
            for c in (lo+(hi-lo)*.24, lo+(hi-lo)*.76):
                b(c-27, c+27, 5, 12, z+18, z+22, LIME)
        b(lo, hi, 0, 6, 712, 749, e.front(bay("027k", h=128), BT+"027a"))
    # A stepped brick flue with cement weathering and a covered pot.
    b(135, 185, 0, 24, 301, 725, SOOT)
    b(139, 181, -11, 20, 725, 833, RED)
    for z, v in ((427, 29), (715, 29), (825, 27)):
        b(131, 189, -4, v, z, z+8, STONE)
    b(142, 178, -6, 17, 833, 848, SOOT)
    b(134, 186, -12, 24, 848, 854, IRON)
    b(350, 365, 0, 12, 304, 714, BT+"027a")
    for z in (434, 571, 684):
        b(346, 369, 0, 16, z, z+7, ASHLAR)
    m.finish()

    e = Elevation(m, (1439, -1352, BANK), "west")
    b = e.band
    b(2, 331, 0, 12, 574, 583, LIME)
    b(0, 335, 0, 18, 646, 654, CORNICE)
    b(-2, 340, 0, 24, 654, 662, STONE)
    for u in (81, 255):
        b(u-67, u+67, 0, 5, 436, 574, e.front(bay("004b"), BT+"004a"), 24)
        b(u-42, u+42, 5, 14, 454, 459, STONE)
        b(u-68, u+68, 0, 5, 583, 646, e.front(bay("004e", h=256), BT+"004a"), 32)
    b(150, 183, 0, 12, 312, 646, ASHLAR)
    b(146, 188, 0, 19, 548, 568, LIME)
    for z in (357, 475, 601):
        b(5, 13, 0, 24, z, z+6, IRON)
    b(6, 12, 14, 20, 307, 651, ZINC)
    m.finish()

    # The north light follows the centre rail into the sorting hall.
    # Set the base below the hip at both ends so no sky can show through.
    b = shed.band
    b(285, 477, -381, -55, 313, 421, SEAM, 32)
    b(278, 484, -387, -47, 416, 426, IRON)
    for u in (333, 429):
        b(u-45, u+45, -56, -51, 354, 412, shed.front(bay("011c"), IRON), 24)
    b(282, 480, -70, -42, 346, 355, ZINC)
    for u in (286, 381, 476):
        b(u-3, u+3, -55, -47, 352, 418, STEEL)
    shed.pitch(275, 487, -390, -44, 426, 27, 68, TIN, end=83)
    m.finish()


def bath_pavement(m):
    """The corner points toward the station arch.

    Both units use the original paired straight and quadrant paving.
    The rotation turns the coloured border with the actual kerb, so
    the radial joints meet the street at the sill, not in the road.
    """
    from math import cos, pi, sin
    cx,cy = -320,1232
    h = BANK+5.75
    def slabs(piece):
        return Surface("concrete/concretefloor028"+piece,.25,.25,
                       sx=(4*cy)%512,sy=(4*cx)%512,rotate=True)
    base = "concrete/concretefloor039b"
    m.trim((-1232,cy-128,BANK),(cx,cy,h),sides(base,top=slabs("c")))
    edge = [(cx,cy)]
    for j in range(13):
        a = pi*j/24
        edge.append((round(cx+128*sin(a),3),round(cy-128*cos(a),3)))
    m.detail.append(m.prism("xy",edge,BANK,h,slabs("d"),16,base))
    m.trim((cx,cy,BANK),(cx+128,1270,h),sides(base,top=Surface(
        "concrete/concretefloor028c",.25,.25,sx=(-4*cx)%512,sy=(4*cy)%512)))
    apron = sides(base,top=Surface("concrete/concretefloor015a",.28,.28))
    m.trim((-1232,cy,BANK),(cx,1299,h),apron)
    m.trim((cx,1270,BANK),(-312,1299,h),apron)
    # One bench for the queue under the old barred window. The clerk
    # can still pass between the booth and the pavement.
    m.prop(CITY+"bench01a",(-424,1250,h+19.44),-90,kind="dynamic_override")
    m.prop(POST+"trashcan_indoor001b",(-1169,1245,h+20.03),160)
    m.prop("props_junk/garbage128_composite001a",(-1137,1242,h+2.2),74,solid=0)
    for x,y,mark in ((-1169,1245,6),(-775,1193,10),(-752,1095,8),(-285,879,6),
                     (-166,865,5),(-172,901,8),(-609,936,9),(-596,1227,8)):
        z = h if y>1104 else BANK
        m.entity("infodecal",(x,y,z+.5),texture=f"decals/decalstain{mark:03d}a")
    m.finish()


def baths(m):
    """Water board baths. The elevated arch is the old boiler hall.

    Only the main shell is structural. Stone ribs coincide with the
    boundaries of the five glazed bays. The steps under the doors face
    the original municipal alignment, not the inspection booth.
    """
    face, left = 1299, -1232
    e = Elevation(m, (left,face,BANK), "south")
    d = e.band
    red = Surface("plaster/plasterwall036a",.31,.31)
    e.plinth(920,417,381,red,RED)
    # Sample the continuous middle of the stucco. There is a painted
    # belt and a crack across the top quarter of the stock sheet.
    # Change courses only where a real moulding can cover the joint.
    def field(a,b,offset):
        plaster = Surface(red.name,fit=(2560,346),sx=offset,sy=149,period=(512,512))
        d(0,920,0,4.5,a,b,e.front(plaster,red),16)
    field(0,141,0)
    field(147,206,213)
    field(212,374,79)
    for lo,hi in ((141,147),(206,212)):
        d(0,920,0,8,lo,hi,"plaster/plasterwall003b")
    d(0,920,0,7.5,374,380,"plaster/plasterwall003b")
    e.pitch(1,919,-425,-2,381,122,174,TIN,end=156)
    e.stack(592,-253,463,width=74,length=52,height=101)
    m.prop("props_rooftop/antennaclusters01a",e.p(316,-209,502),17,solid=0)
    m.finish()
    for i in range(5):
        u = 92+184*i
        m.prop(path("quay_brow"),e.p(u,7,0),solid=0)
        if i == 2:
            continue
        d(u-92,u+92,4,10.87,0,20,RUBBLE)
        d(u-92,u+92,4,13.5,20,23.1,ASHLAR)
        m.prop(path("quay_screen"),e.p(u,7,0),solid=0)
        # Prevent a pedestrian or carried item sinking into the grille.
        d(u-54,u+54,5,18.4,23.1,141,"tools/toolsinvisible",32)
        if i == 1:
            m.prop(path("quay_order"),e.p(u,20.6,0),solid=0)
    # Piers in exposed stone. The cap hides the seam where adjacent
    # sections of sheet metal have been folded over the same joint.
    for i in range(6):
        u = i*184
        d(u-10.5,u+10.5,0,22,0,397,RUBBLE,24)
        d(u-14,u+14,-1,28,0,31,STONE)
        d(u-15,u+15,2,29.5,31,37,STONE)
        d(u-13,u+13,2,28,377,387,ASHLAR)
        d(u-16,u+16,-4,31,387,402,STONE)
        d(u-13,u+13,-3,27,402,408,SEAM)
        for side in (-1,1):
            v = u+side*11.85
            d(v-1.6,v+1.6,1,15.65,37,377,LIME,32)
    m.finish()
    # Blue doors raised above the former high-water mark. A single
    # mechanical lock was fitted when the hall was taken out of service.
    d(383,537,2,49,5.75,12.8,GRANITE)
    d(408,512,2,8,12.8,118,e.front(fitted_panel("metal/metaldoor001a"),STEEL),8)
    for x in (405,515):
        d(x-5,x+5,3,17,12.8,145,"plaster/plasterwall003b")
        d(x-8,x+8,1,21,12.8,29,STONE)
    d(402,518,3,15,118,124,IRON)
    d(408,512,4,7,124,143,e.front(fit("glass/glasswindow008a",512,128),IRON),8)
    for x in (396,524):
        d(x-2.5,x+2.5,76,84,137,165,STEEL)
    m.prop(path("quay_type"),e.p(460,86.5,152),solid=0)
    m.prop("props_combine/combine_lock01",e.p(460,12.7,59),-90,solid=0)
    m.prop(path("quay_tag"),e.p(461,23.5,52),angles=(0,0,-4),solid=0)
    m.entity("func_button",e.p(460,15,59),targetname="n9_seal",spawnflags=1025,
             wait=.92,sounds=0,children=[m.brush(e.p(448,22,42),e.p(472,8,76),
                                                "tools/toolsinvisible")])
    # A rain hood on steel angle brackets. Main bearing plate is clear
    # of the fanlight and both straps land on masonry, never on glass.
    for u in (398,522):
        x = left+u
        d(u-2,u+2,3,23,92,137,IRON)
        d(u-3,u+3,11,77,136,140,IRON)
        m.girder("yz",(face-22,BANK+96),(face-68,BANK+137),x-2,x+2,4,IRON)
    d(386,534,10,80,140,144,COPPER)
    d(385,535,78,81,135,145,STEEL)
    m.prop(CITY+"light_domelight02_on",e.p(460,47,140),solid=0)
    m.lamp(e.p(460,55,121),WARM,96,218)
    m.finish()


def service_return(m,wall):
    """Chimney wall beside the closed stair. A twin intake fills the
    bottom of the old coal hatch. The two service risers terminate in
    the masonry, away from the window surround and from the rain pipe.
    """
    d=wall.band
    # A broad patch of old brick remains where the render came off.
    # Keep the brick axes continuous around all four sides of the hatch.
    red=Surface("brick/brickwall014a",.205,.205)
    d(5,239,0,9,0,29,RUBBLE)
    d(5,239,0,7,29,54,red,8)
    d(5,239,0,7,86,144,red,8)
    for a,b in ((5,37),(69,72),(104,239)):
        d(a,b,0,7,54,86,red,8)
    for u in (53,88):
        # Back flange x=0. The vanes project a further 7.6 HU.
        d(u-16,u+16,0,4,54,86,SOOT)
        m.prop("props_silo/wall_vent",wall.p(u,4,70),solid=0)
    d(26,115,7,17,48,54,CORNICE)
    for u in (33,70.5,108):
        d(u-4,u+4,7,13,54,86,STEEL)
    d(28,113,7,15,86,92,STEEL)
    d(25,116,7,18,92,98,LIME)
    m.prop(CITY+"gasmeter003a",wall.p(159,13.56,80),solid=0)
    m.entity("infodecal",wall.p(67,7.4,111),texture="decals/wallstain01a")
    m.entity("infodecal",wall.p(184,7.4,77),texture="decals/wallstain01a")
    for a,b,lip,z,h,mat in ((5,239,14,29,33,STONE),(4,242,12,144,156,ASHLAR),
                            (2,242,17,156,161,STONE),(2,242,15,574,581,ASHLAR),
                            (2,242,18,646,654,ASHLAR),(2,242,24,654,661,STONE),
                            (2,242,26,661,665,STEEL)):
        d(a,b,0,lip,z,h,mat)
    # Turn the side lights on the same floor lines as the front.
    # The cornice and roof already exist along the adjoining street.
    for u in (58,167):
        for j,base in enumerate((161,299,437)):
            d(u-53,u+53,0,4,base,base+137,
              wall.front(bay("002b" if not j else "002l"),ASHLAR))
            d(u-44,u+44,4,14,base+18,base+22,LIME)
        d(u-53,u+53,0,4,581,646,wall.front(bay("002d",h=256),ASHLAR))
    wall.rainwater(222,579)
    m.entity("infodecal",(-1346,-1180,FOOTWAY+.39),texture="decals/decalstain007a")
    m.finish()


def flanks(m):
    """The lock gates join two raised streets at the limits of the reach."""
    b, t = m.structural, m.trim
    # Street volumes. The old apartment wing turns into the delivery yard
    # and the tramway workshops meet the rear of the converter.
    for origin, face, family, count, height, width, depth, door, decks, vents in (
        ((-1390, -1160, BANK), "north", "limestone", 5, 4, 166, 518, 2, (1, 3), (0, 1)),
        ((2194, -1043, BANK), "north", "ministry", 5, 4, 151, 638, 1, (1,), (2,)),
        ((-2228, 948, BANK), "south", "office", 6, 3, 166, 574, 3, (), (2,)),
    ):
        Elevation(m, origin, face).tenement(family, count, height, door=door,
                                           depth=depth, bay_width=width,
                                           balcony=decks, smoke=vents)
    # Window returns on the three exposed party walls. These are service
    # stairs and side entrances: narrow glazing and plated basement vents.
    service_return(m,Elevation(m,(-1390,-1402,BANK),"east"))
    for x, y, face, span, floors in ((-1232, 948, "east", 350, 3),
                                     (1439, -1043, "west", 309, 4)):
        wall = Elevation(m, (x, y, BANK), face)
        d = wall.band
        d(0, span, 0, 7, 0, 41, RUBBLE)
        for z in (41, 144, 160+138*(floors-1)):
            d(-3, span+2, 0, 16, z, z+10, LIME)
        for u in (span*.22, span*.71):
            d(u-36, u+36, 0, 6, 56, 114, wall.front(fit("brick/brickwall014b"), ASHLAR))
            for j in range(floors-1):
                z = 163 + j*138
                d(u-52, u+52, 0, 4, z, z+132, wall.front(bay("013c"), ASHLAR))
                d(u-31, u+31, 4, 15, z+21, z+25, LIME)
        wall.pipes(span-12, 204+138*(floors-1))
        m.finish()
    b((312, 1288, BANK), (380, 1656, 285), RED, 32)
    for h in (42, 216):
        t((309, 1267, h), (388, 1288, h+9), CORNICE)
    # Former carriage shed between the canteen and the eastern flats.
    b((678, -1758, BANK), (1439, -1352, 258), BRICK, 32)
    e = Elevation(m, (1439, -1352, BANK), "north")
    e.band(-1, 761, 0, 7, 0, 29, BASE)
    e.band(-5, 764, 0, 19, 181, 193, STONE)
    e.band(-6, 768, 0, 21, 292, 307, CORNICE)
    for u in (127, 381, 635):
        e.band(u-102, u+102, 0, 10, 0, 160, e.front(fit("metal/metaldoor032a"), STEEL))
        e.band(u-108, u+108, 0, 22, 160, 179, IRON)
        e.band(u-103, u+103, 0, 6, 200, 286, e.front(bay("011c", nx=2), RED))
        for x in (u-113, u+113):
            e.band(x-5, x+5, 0, 20, 0, 160, IRON)
    # A pedestrian wicket has been let into the eastern rolling door.
    # Keep the centre bay usable to a van all the way to the carriageway.
    for x in (1262, 1362):
        t((x-3, -1343, BANK), (x+3, -1333, 112), STEEL)
        m.girder("yz", (-1337, 55), (-1287, 98), x-2, x+2, 4, IRON)
        t((x-3, -1342, 96), (x+3, -1271, 101), IRON)
    t((1251, -1345, 101), (1373, -1271, 107), SEAM)
    t((1251, -1273, 96), (1373, -1269, 107), STEEL)
    m.prop(CITY+"light_domelight02_on", (1312, -1301, 101), solid=0)
    m.lamp((1312, -1300, 76), WARM, 103, 226)
    enamel(m, "mailband", (1058, -1327, 128), "north", 131, 27, thickness=5)
    t((1277, -1342, BANK), (1347, -1337, 86), IRON)
    portal(m, "nine", "dispatch", "north", narrow=True, distance=96, label="dispatch")
    # Old tram gauge, interrupted where the canal road was repaved.
    for x in (1027, 1089):
        t((x-4, -1342, BANK), (x+4, -878, BANK+1.4), IRON)
        t((x-2, -1342, BANK+1.4), (x+2, -878, BANK+2), STEEL)
    e.pitch(-11, 772, -416, 28, 307, 83, 165, SEAM, end=64)
    shed_roof(m, e)
    for x in (878, 905):
        m.prop("props_rooftop/roof_vent001", (x, -1540, 338), solid=0)
    m.finish()
    # Both transverse streets pass over the canal. The parapets look
    # through to street elevations instead of terminating in empty sky.
    for sign in (-1, 1):
        a, c = segment(sign, 2184, 2226)
        b((a, -1700, BANK), (c, -784, 74), BRICK, 32)
        b((a, 784, BANK), (c, 1656, 74), BRICK, 32)
        a, c = segment(sign, 2136, 2184)
        for bank, stop in ((-1, 1312), (1, 1288 if sign > 0 else 1120)):
            p, q = segment(bank, 780, stop)
            b((a, p, BANK), (c, q, 74), BASE, 32)
            t((a-7, p, 74), (c+7, q, 126), RUBBLE)
            t((a-11, p, 126), (c+11, q, 136), STONE)
        # A street crossing the arch breaks the parapet silhouette
        # into party walls, dormers and a lower building at its centre.
        plots = (
            ("office", 5, 3, 160, 2267, 1, (), (0, 3)),
            ("apricot", 4, 5, 156, 2245, 2, (2, 3), (1,)),
            ("limestone", 3, 3, 160, 2304, 1, (1,), (0,)),
            ("mustard", 4, 4, 161, 2230, 2, (1, 2), (3,)),
            ("ministry", 5, 5, 162, 2258, 2, (), (1, 3)),
        )
        if sign < 0:
            plots = (plots[4], plots[2], plots[0], plots[3], plots[1])
        y = 1679*sign
        for family, bays, floors, wide, offset, door, decks, vents in plots:
            facade = Elevation(m, (sign*offset, y, 74), "west" if sign > 0 else "east")
            facade.tenement(family, bays, floors, bay_width=wide, door=door,
                            depth=END-offset-18, balcony=decks, smoke=vents)
            y -= sign*bays*wide

    # Transformer siding. Keep an actual 140 HU gap along the intake
    # wall where crew pass the grinder cart to the relay house.
    b((1848, 1006, BANK), (2136, 1656, 206), BASE, 32)
    b((1848, 812, BANK), (2136, 1006, BANK+38), CONC, 32)
    for x in (1917, 2051):
        m.prop(CITY+"substation_stripebox01a", (x, 933, BANK+131), -90)
        for z in (4, 98):
            t((x-17, 1003, z), (x+17, 1009, z+34), STEEL)
        m.prop(CITY+"fence01a", (x, 824, BANK+91), 90)
    for x in (1853, 1990, 2132):
        t((x-4, 817, BANK), (x+4, 828, BANK+187), IRON)
    t((1848, 818, BANK+176), (2136, 827, BANK+187), STEEL)
    m.finish()


def stripped_estate(m):
    """The rolling gear of the estate went to the mail yard. Set its
    sills and cross members onto four hollow blocks on their sides.
    Keep all four fixed. A movable support would leave a floating hull.
    """
    from math import cos, radians, sin
    x,y=-1683,-952
    yaw=171
    s,c=sin(radians(yaw)),cos(radians(yaw))
    m.prop("props_vehicles/car002b",(x,y,BANK+30.17),yaw)
    for a,b,turn in ((-45,26,-4),(-47,-25,4),(45,25,-7),(44,-26,3)):
        p=(x+c*a-s*b,y+s*a+c*b,BANK+5.04)
        m.prop("props_junk/cinderblock01a",p,angles=(0,yaw+turn,90),
               kind="dynamic_override",solid=0,DisableBoneFollowers=1,
               fademindist=869,fademaxdist=1331)
    m.entity("infodecal",(x,y,BANK+.37),texture="decals/decalstain006a")
    m.prop("props_junk/garbage128_composite001b",(-1783,-992,BANK+2.7),76,solid=0)


def tree_pits(m):
    """Shade at the embankment. Worn crossing and cartway left bare.
    No solid or collision on weeds growing in the gravel.
    """
    for x,y,model,angle in ((-1588,-720,"bush2",163),(-1538,-775,"grass_cluster01",7),
                            (-751,-781,"grass_cluster01a",33),(-804,-754,"ferns03",157),
                            (-119,-716,"bush2",77),(-72,-762,"ferns02",19),
                            (1224,-775,"grass3",121),(1259,-720,"grass_cluster01",6),
                            (1795,-728,"bush2",48),(1739,-772,"grass3",147)):
        m.prop("props_foliage/"+model,(x,y,BANK+2.86),angle,solid=0,
               disableshadows=1,fademindist=936,fademaxdist=1470)
    for x,y in ((-1537,-707),(-820,-722),(-67,-694),(1786,-817)):
        m.entity("infodecal",(x,y,BANK+.45),texture="decals/leaves_ground01")


def street(m):
    t = m.trim
    # The carriageway runs between the pavement and the pollarded
    # trees. Drop the old median kerb where people cross the road.
    for x0,x1 in ((-2090,-658),(-425,259),(625,2022)):
        t((x0,-875,BANK-.5),(x1,-861,BANK+1),CURB)
    for x, model, angle in ((-1560, "01a", 54), (-776, "03a", -93),
                            (-102, "01a", 194), (1244, "01a", 21),
                            (1768, "03a", 138)):
        y = -749
        t((x-55, y-55, BANK-2), (x+55, y+55, BANK+3), "nature/gravelfloor004a")
        for u in (x-58, x+58):
            t((u-4, y-62, BANK), (u+4, y+62, BANK+7), GRANITE)
        for v in (y-58, y+58):
            t((x-54, v-4, BANK), (x+54, v+4, BANK+7), GRANITE)
        m.prop("props_foliage/tree_deciduous_"+model, (x, y, BANK+2), angle)
    tree_pits(m)
    # The abandoned mail van faces the water with the sliding door
    # towards the depot. Leave the centre bay free for deliveries.
    m.prop("props_vehicles/van001a_nodoor",(782,-1062,BANK+34.15),88)
    stripped_estate(m)
    m.prop(CITY+"bench01a", (-1616, -550, BANK+20), -90, kind="dynamic_override")
    m.prop(CITY+"bench01a", (1220, -550, BANK+20), -90, kind="dynamic_override")
    # Civil Protection has requisitioned the water board's cart. The
    # boards follow the side of the booth. No free-standing blocks
    # in the approach from the bridge to the ticket inspector.
    m.prop("props_combine/combine_booth_short01a",(-652,1052,BANK+29.86),-90)
    for x in (-753,-551):
        m.prop("props_combine/combine_barricade_med01a",(x,1018,BANK+29.93),-90)
    m.prop("props_vehicles/apc001",(-1675,738,BANK+47.54),95,kind="dynamic_override")
    # Timber wagon with the drawbar turned toward the closed loading bay.
    # The original axle and wheels set the datum for the saddle.
    bed = (-293,872,BANK+44.81)
    m.prop("props_vehicles/trailer002a",bed,180)
    m.prop(path("water_cistern"),bed,180)
    m.prop("props_junk/metalbucket01a",(-167,890,BANK+8.12),-15,
           kind="physics",spawnflags=1)
    m.finish()
    # Both handles draw from the same metered header. The release is
    # recorded by the story, never by the button's unconditional outputs.
    m.entity("func_button",(-166,872,-1),targetname="n9_cart",spawnflags=1025,
             sounds=3,wait=1.84,children=[m.brush((-176,846,-14),(-156,898,12),
                                                 "tools/toolsinvisible")])
    water_stream(m,(-167,890,bed[2]-11.24),BANK+.42,"n9_pour","n9_tail","n9_drip")
    # A dormant child is hidden until the resident actually exists.
    # Never attach to a global target during VBSP activation: actors
    # are spawned by the campaign after the BSP has loaded.
    # The jar has no prop_data. A normal prop_dynamic exposes both
    # StartDisabled and Enable in Hammer as well as at runtime.
    m.prop(path("quay_jar"),(-222,860,45),kind="dynamic",solid=0,
           name="n9_jar",StartDisabled=1,DisableBoneFollowers=1,disableshadows=1)
    m.entity("logic_relay",(-232,848,55),targetname="n9_grip",events=[
        out("OnTrigger","n9_jar","SetParent","c27_lajos"),
        out("OnTrigger","n9_jar","SetParentAttachment","anim_attachment_RH",delay=.031),
        out("OnTrigger","n9_jar","SetLocalAngles","-86 0 -3",delay=.067),
        out("OnTrigger","n9_jar","SetLocalOrigin","3.34 0.88 0.43",delay=.067),
        out("OnTrigger","n9_jar","Enable",delay=.11)])
    # Tram feeders run to the pump station. The line across to the
    # houses uses the old insulators above the carriage shed.
    def sag(name, points, slack):
        for i, p in enumerate(points):
            nxt = i+1 < len(points)
            m.entity("move_rope" if nxt else "keyframe_rope", p, targetname=f"n9_{name}{i}",
                     NextKey=f"n9_{name}{i+1}" if nxt else "", Slack=slack, Subdiv=3,
                     Type=0, RopeMaterial="cable/cable", Width=2, TextureScale=1,
                     PositionInterpolator=2, Collide=0, Breakable=0, Dangling=0)
    for i in (-1, 1):
        x = 83*i
        sag("volts"+str(i+2), [(x, 1441, 546), (846+x, 1024, 380), (1390+x, 892, 503)], 24)
        sag("house"+str(i+2), [(1390+x, 892, 503), (1390+x, 484, 423),
                               (1390+x, -656, 423), (1390+x, -1351, 304)], 33)
    for y in (484, -656):
        t((1384, y-6, BANK), (1396, y+6, 427), IRON)
        t((1299, y-5, 409), (1481, y+5, 416), STEEL)
        for x in (1307, 1473):
            t((x-6, y-6, 416), (x+6, y+6, 426), ZINC)
    for x, y, angle in ((-1249, -608, 0), (937, -676, 0),
                        (-1225, 606, 180), (-401, 661, 180)):
        m.prop(CITY+"lamppost03a_on", (x, y, BANK), angle, solid=0)
        t((x-6, y-6, BANK), (x+6, y+6, BANK+178), CLIP)
        # The hood masks the upper shaft. Keep the pool on the handrail
        # instead of baking an unshielded point source into the arm.
        m.entity("light_spot", (x, y+(88 if angle == 0 else -88), 358),
                 angles=f"0 {90+angle} 0", pitch=-69, _inner_cone=21, _cone=49, _exponent=1,
                 _light=vec([*PUBLIC, 700]), _lightHDR="-1 -1 -1 1", _lightscaleHDR=1,
                 _quadratic_attn=1, _linear_attn=0, _constant_attn=0, _distance=761)
    m.finish()


def standpipe(m):
    # A public column, not an industrial gate valve. The bore and its
    # handle face the curb where people stop with the empty bottles.
    x, y, z = -1092, -778, BANK
    m.prop(path("water_pillar"),(x,y,z))
    # A simple buried support for physics objects on the round-ended
    # flagstone. The casting has its own convex collision.
    invisible = "tools/toolsinvisible"
    m.trim((x-43,y-29,z),(x+43,y+17,z+2.19),invisible)
    m.prop("props_junk/metalbucket01a",(x-23,y-12,z+10.32),24,
           kind="physics",spawnflags=1)
    for u,v,angle in ((27,-9,50),(35,-17,78)):
        m.prop("props_junk/glassjug01",(x+u,y+v,z+2.32),angle,kind="physics",spawnflags=1)
    pivot = (x+6.14,y,z+38.4)
    m.entity("func_rot_button",pivot,targetname="n9_tap",spawnflags=1024+64,
             wait=1.46,sounds=3,distance=17,speed=72,dmg=0,
             children=[m.brush((x-6,y-14,z+27),(x+13,y-4,z+48),invisible)])
    m.prop(path("water_handle"),pivot,kind="dynamic_override",name="n9_lever",
           solid=0,parentname="n9_tap")
    water_stream(m,(x,y-14,z+30.43),z+2.82,"n9_fill","n9_stream","n9_spill")
    m.finish()


def water_stream(m,spout,bed,relay,stream,sound):
    # The water comes from the nozzle, not the player's view. Only
    # trigger the relay after the campaign has granted the draw.
    from water_jet import LENGTH
    x,y,z = spout
    m.prop(path("water_jet"),spout,kind="dynamic",name=stream,
           solid=0,disableshadows=1,DisableBoneFollowers=1,StartDisabled=1,DefaultAnim="idle",
           rendermode=1,renderamt=112,modelscale=round((z-bed)/LENGTH,4))
    m.entity("ambient_generic",(x,y,bed+1.18),targetname=sound,
             message="ambient/levels/canals/water_rivulet_loop2.wav",health=4,pitch=100,
             pitchstart=100,radius=256,spawnflags=16)
    m.entity("logic_relay",(x,y-22,z+.57),targetname=relay,
             events=[out("OnTrigger",stream,"SetAnimation","pour",delay=.13),
                     out("OnTrigger",stream,"TurnOn",delay=.15),
                     out("OnTrigger",sound,"PlaySound",delay=.31),
                     out("OnTrigger",stream,"TurnOff",delay=1.82),
                     out("OnTrigger",sound,"StopSound",delay=1.92)])


def moorings(m):
    # Two working craft. Static moorings support the ropes. Leave the
    # rescue stairs completely free and enough water for a crouched swim.
    t = m.trim
    for i, (boat, x, y, z, yaw, at) in enumerate((
        ("boat001a", -1854, 248, 10, 0, (-1759, 336)),
        ("boat002b", 1746, -258, 8, 178, (1685, -336)),
    )):
        m.prop(PORT+boat, (x, y, WATER+z), yaw, kind="dynamic_override")
        dx = 100 if not i else -63
        m.entity("move_rope", (x+dx, y, WATER+z+16), targetname=f"line{i}",
                 NextKey=f"cleat{i}", Slack=11, Subdiv=3, MoveSpeed=64, Dangling=0, Breakable=0,
                 Type=0, RopeMaterial="cable/rope", Width=1.8, TextureScale=1, Collide=0, Barbed=0)
        m.entity("keyframe_rope", (*at, LOW+14), targetname=f"cleat{i}",
                 Type=0, RopeMaterial="cable/rope", Width=1.8, TextureScale=1, Collide=0)
    # Low outfalls discharge into the reach on the quieter side. Rust
    # blooms radiate down from the holes, well below normal foot level.
    for x, bank in ((-903, -1), (972, 1), (-156, 1)):
        m.entity("infodecal", (x, bank*479, -112), texture="decals/decalconcretedrain002a")
    for x, y, h, decal in ((-441, -479, -122, "decalgraffiti005a"),
                            (-1337, 479, -104, "decalgraffiti012a"),
                            (-87, 1672, 62, "decal_posters005a"),
                            (-156, -1395, 49, "decal_posters003a"),
                            (-308, 1259, 122, "decal_signfire001a"),
                            (505, 1198, 19, "decal_posters001a"),
                            (1106, -1341, 24, "decalgraffiti007a"),
                            (1019, -1341, 62, "decal_posters001a")):
        m.entity("infodecal", (x, y, h), texture="decals/"+decal)
    # A dry crate of spares for the pump and a pallet ready for the van.
    m.prop("props_junk/wood_pallet001a", (350, 1132, BANK+6), -5, kind="physics", spawnflags=1)
    m.prop("props_junk/plasticcrate01a", (345, 1134, BANK+18), -7, kind="physics", spawnflags=1)
    for x, y in ((1220, -1308), (1184, -1298)):
        m.prop(CITY+"oildrum001", (x, y, BANK+1), kind="physics", spawnflags=1)
    # A pipe rack at the loading shed puts a low foreground shape in
    # front of the shutters while keeping the handcart route walkable.
    for x in (738, 888):
        t((x-10, -1311, BANK), (x+10, -1258, BANK+12), TIMBER)
        for y in (-1309, -1260):
            t((x-5, y-4, BANK+7), (x+5, y+4, BANK+46), STEEL)
    for y, h in ((-1295, 22), (-1274, 22), (-1284, 39)):
        section = [(y+u, BANK+h+v) for u, v in
                   ((-10,-4), (-4,-10), (4,-10), (10,-4), (10,4), (4,10), (-4,10), (-10,4))]
        m.detail.append(m.prism("yz", section, 710, 917, ZINC, 16))
    m.finish()


def paths(m):
    def point(x, y, z=BANK):
        m.node(x, y, z+6)

    # Approaches via the driver arch and the two entrances to the pump.
    for y in (1561, 1348, 1118, 892, 678):
        point(68, y)
    for x in (-1052, -793, -287, 315, 467):
        if x in (-1052,-793):
            point(x,1183,BANK+5.75)
        else:
            point(x,1010)
    for x in (-1921, -1662, -1433, -1160, -918, -695, -466, -234, 262, 434):
        point(x, 572)
    for x in (664, 814, 968, 1122, 1323, 1512, 1712, 1914):
        point(x, 565)
    for x, y in ((-382, 1097), (-677, 761), (-868, 748), (-1111, 804),
                 (-1367, 795), (-1931, 799), (324, 833), (545, 1055), (555, 793)):
        point(x, y)
    # The approach to the second standpipe is from the clear street,
    # not between the tank and the axle. The night inspection goes
    # around the shield and reaches the padlock from the raised walk.
    for x,y in ((-99,827),(-133,998),(-467,937),(-496,880),(-502,762),
                (-294,730),(-889,989),(356,622),(-663,-1229)):
        point(x,y)
    for x,y in ((-377,1161),(-560,1175),(-947,1147)):
        point(x,y,BANK+5.75)
    # Upper and lower crossings. No path uses the water bed. The dry
    # pipe walk remains optional while the grille is shut.
    for y in (-566, -347, -162, 22, 233, 408):
        point(BRIDGE, y)
    for y in (-266, -86, 123, 298):
        point(PIPE, y, LOW)
    for bank in (-1, 1):
        # Pass landward of each mooring and outboard of the stairs.
        # A loaded character can clear the stringer even at high water.
        for x in (-1980, -1782, -1585, -1440, -1262, -1081, -913, -747, -626, -432,
                  -205, 20, 242, 440, 646, 810, 982, 1150, 1302, 1432, 1607, 1810, 1998):
            gap = (-1081 <= x <= -626 or 982 <= x <= 1432) if bank > 0 else (
                    -1262 <= x <= -747 or 810 <= x <= 1302)
            point(x, bank*(352 if gap else 406), LOW)
        for start, end in (((-664, -888), (1056, 1280)) if bank > 0 else
                           ((-1192, -968), (1192, 968))):
            sign = 1 if end > start else -1
            for u, z in ((-53, LOW), (11, LOW+11), (87, LOW+58),
                         (164, LOW+105), (219, BANK+1), (270, BANK+2)):
                point(start+u*sign, 433*bank, z)
    point(1504, 407, LOW)
    for x in (-1946, -1712, -1438, -1221, -1028, -852, -628, -423, -186,
              62, 254, 619, 846, 1022, 1234, 1447, 1644, 1857, 2013):
        point(x, -598)
    for x in (-1956, -1751, -1493, -1271, -1032, -781, -544, -288, -69,
              207, 433, 675, 851, 1060, 1274, 1436, 1652, 1864, 2030):
        point(x, -887 if x > -1593 else -778)
    for x in (-1930, -1483, -1258, -1003, -787, -544, -299, -93, 209, 416, 667, 914, 1102, 1327):
        point(x, -1079)
    for x in (-1264, -993, -721, -544, -348, -73, 208, 420, 653, 878, 1058, 1321):
        point(x,-1246 if x<770 else -1211,FOOTWAY if x<650 else BANK)


def canal_sun(m):
    m.entity("info_player_start", (112, 1554, BANK+6), angles="0 270 0")
    m.entity("light_environment", (52, -409, 330), angles="0 142 0", pitch=-47,
             _light="255 226 181 552", _ambient="170 196 231 137", _lightHDR="-1 -1 -1 1",
             _ambientHDR="-1 -1 -1 1", _lightscaleHDR=1, _AmbientScaleHDR=1, SunSpreadAngle=3)
    m.entity("env_fog_controller", (61, 733, 147), fogenable=1, fogstart=636, fogend=5270,
             fogmaxdensity=.65, fogcolor="153 174 186", fogcolor2="202 207 205",
             use_angles=1, angles="0 142 0", farz=9520, spawnflags=1)
    m.entity("env_tonemap_controller", (86, 785, 298), targetname="city_tone")
    for x, y, z in ((0, 1385, 24), (529, 777, 42), (440, -12, 26), (1431, 382, -115),
                    (-1312, 87, -99), (-654, -1025, 32), (621, -800, 25)):
        m.entity("env_cubemap", (x, y, z), cubemapsize=0)
    m.entity("env_soundscape", (10, 1433, 53), soundscape="canals_tunnel_dry", radius=280)
    for x in (-1020, 711):
        m.entity("env_soundscape", (x, 0, 46), soundscape="canals_canal_water_industrial", radius=2600)
    m.entity("env_soundscape", (-272, -1262, 33), soundscape="d1_trainstation.QuietCourtyard", radius=568)
    for file, position, volume, radius in (
        ("dam_water_loop2", (2062, -120, -137), 4, 1160),
        ("water_rivulet_loop2", (-2034, 91, -146), 5, 1200),
        ("generator_ambience_loop1", (1042, 653, 16), 4, 576),
    ):
        m.entity("ambient_generic", position, message=f"ambient/levels/canals/{file}.wav",
                 health=volume, pitch=100, pitchstart=100, radius=radius, spawnflags=0)
    skyline(m, city_north=-6042)


def canal_nine():
    m = District("sky_day01_04")
    basin(m)
    footbridge(m)
    walks(m)
    pipe_walk(m)
    converter(m)
    headworks(m)
    landing_front(m)
    baths(m)
    bath_pavement(m)
    flanks(m)
    street(m)
    standpipe(m)
    moorings(m)
    paths(m)
    canal_sun(m)
    return m
