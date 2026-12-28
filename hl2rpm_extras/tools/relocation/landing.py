"""Stair C on the towpath. Arrival hall, night porter's window, canteen,
shared rooms and the inner court of a former tenement.

The two pavement doors land in the same house. A ring passage connects
them at grade. The upper doors face a gallery, reached from the front
stair and from an iron return in the laundry yard.
"""
from __future__ import annotations

from architecture import District, Surface, CLIP, ND, SKY, fit, sides, out
from civic import enamel, rail, stairs
from doorways import portal
from facades import Elevation, SEAM
from hall import head
from railway import (BASE, BRICK, CEILING, CONC, CORNICE, GRANITE, IRON, LIME, NAVY,
                     NEUTRAL, PLASTER, PUBLIC, RUBBLE, SLABS, STEEL, STONE, TIMBER,
                     TRIM, WARM, ZINC)

CITY = "props_c17/"
LAB = "props_lab/"
JUNK = "props_junk/"
HOUSE = "props_interiors/"
LAUNDRY = "props_wasteland/"
PINE = "wood/woodwall002a"
BOARD = "wood/woodfloor007a"
STAIR = "concrete/concretestair004a"
ROSE = "plaster/plasterwall009b"
DRY = "plaster/plasterwall014a"
OCHRE = "plaster/plasterwall005a"
WASH = "plaster/plasterwall017a"
SKIRT = "plaster/plasterwall024b"
MOTTLE = "plaster/plasterwall007a"
MILK = "tile/tilewall006a"
GREEN = "tile/tilefloor008a"
CHESS = "tile/tilefloor001a"
HEX = "tile/tilefloor018a"
STONEWARE = "tile/tilefloor011a"
IRONSTEP = "metal/metalfloor007a"
CT = "building_template/courtyard_template"
UP = 160


def fixed(m, mdl, at, yaw=0, *, solid=6, **kwargs):
    m.prop(mdl, at, yaw, kind="dynamic_override", solid=solid, **kwargs)


def loose(m, mdl, at, yaw=0):
    m.prop(mdl, at, yaw, kind="physics", spawnflags=1)


def wall(m, axis, line, a, c, z0, z1, material, holes=()):
    """A load-bearing ribbon with non-overlapping doors or windows.

    Each opening is (left, right, sill, head) along the given axis.
    Preserve actual cuts in the walls for VIS, sunlight and AI traces.
    """
    def span(start, stop, low, high):
        if stop == start or low == high:
            return
        if start > stop or low > high:
            raise ValueError((axis, line, start, stop, low, high))
        if axis == "x":
            m.structural((start, line[0], low), (stop, line[1], high), material)
        else:
            m.structural((line[0], start, low), (line[1], stop, high), material)

    cursor = a
    for left, right, sill, top in holes:
        if not (cursor <= left < right <= c and z0 <= sill < top <= z1):
            raise ValueError((axis, line, cursor, left, right, c, sill, top))
        span(cursor, left, z0, z1)
        span(left, right, z0, sill)
        span(left, right, top, z1)
        cursor = right
    span(cursor, c, z0, z1)


def north_wing(m):
    b = m.structural
    # The tiled part of the arcade is on the centre line of the gate.
    for x0, x1, floor in ((-700, -160, SLABS), (-160, 162, STONEWARE),
                          (162, 411, BOARD), (411, 981, HEX), (981, 1200, GREEN)):
        b((x0, -24, -32), (x1, 674, 0), sides(top=Surface(floor, .21, .21)))

    # 144 clear at grade. A rectangular stairwell punches the slab.
    for x0, x1, y0, y1, mat in (
        (-700, -254, -24, 210, STONEWARE), (-700, -254, 574, 674, SLABS),
        (-700, -676, 210, 574, SLABS), (-254, 162, -24, 674, STONEWARE),
        (162, 636, -24, 674, BOARD), (636, 1200, -24, 674, TIMBER),
    ):
        b((x0, y0, 144), (x1, y1, UP), sides(CONC, top=mat, bottom=CEILING))
    b((-700, -24, 300), (1200, 674, 324), sides(BRICK, bottom=CEILING))
    b((-700, 0, 0), (-676, 650, 300), PLASTER)
    b((1176, 0, 0), (1200, 650, 300), WASH)
    # 10 HU between the return and both movable leaves.
    b((-700, 650, 0), (1200, 674, 144), WASH)
    b((-700, 650, UP), (1200, 674, 300), OCHRE)

    # Two cross-passages to the courtyard. The first was wide enough
    # for a cart. The right hand opening runs past the kitchen counter.
    court = sides(WASH, south=DRY)
    wall(m, "x", (-24, 0), -700, 1200, 0, 144, court,
         [(-577, -443, 38, 112), (-368, -232, 38, 112), (-91, 91, 0, 132),
          (209, 334, 44, 114), (515, 635, 44, 114), (700, 804, 0, 115),
          (880, 951, 44, 114), (1042, 1128, 69, 122)])
    wall(m, "x", (-24, 0), -700, 1200, UP, 300, court,
         [(-571, -487, 208, 272), (-394, -310, 208, 272), (-74, 50, UP, 275),
          (197, 277, 200, 274), (363, 443, 200, 274), (503, 583, 200, 274),
          (765, 815, UP, 269), (913, 985, 200, 274), (1060, 1132, 200, 274)])
    # Porter, serving hall, scullery. Leave a 156 HU transverse route
    # behind the south row of windows so the block has no dead corridor.
    skirt = Surface(SKIRT, .28125, 144/512)
    painted = sides(WASH, east=skirt, west=skirt)
    wall(m, "y", (-160, -138), 0, 650, 0, 144, painted,
         [(69, 165, 0, 112), (400, 550, 0, 126)])
    wall(m, "y", (162, 182), 0, 650, 0, 144, painted,
         [(52, 209, 0, 119), (270, 344, 0, 106), (401, 559, 42, 107)])
    wall(m, "x", (224, 244), 182, 411, 0, 144, WASH, [(238, 336, 44, 107)])
    wall(m, "y", (411, 433), 0, 650, 0, 144, sides(WASH, east=MILK),
         [(52, 209, 0, 119), (352, 432, 67, 117)])
    wall(m, "x", (192, 210), -676, -160, 0, 144, PLASTER)
    wall(m, "y", (981, 997), 0, 650, 0, 144, MILK,
         [(73, 166, 0, 109), (228, 526, 40, 111)])

    # Residents above the hall. Rooms open inwards so the gallery and
    # the staircase stay clear during a conversation at either door.
    upper = Surface(SKIRT, .28125, 140/512, sy=UP*512/140)
    painted = sides(WASH, east=upper, west=upper)
    wall(m, "y", (162, 178), 0, 650, UP, 300, painted,
         [(55, 160, UP, 274), (375, 425, UP, 269)])
    wall(m, "x", (217, 233), 178, 636, UP, 300, WASH)
    wall(m, "y", (636, 654), 0, 650, UP, 300, OCHRE)
    wall(m, "x", (387, 403), 654, 1176, UP, 300, Surface(ROSE, .29, 140/512, sy=UP*512/140),
         [(838, 932, UP, 272)])
    wall(m, "y", (-255, -239), 0, 210, UP, 300, WASH,
         [(68, 148, UP, 265)])
    wall(m, "x", (192, 210), -676, -255, UP, 300, PLASTER)
    portal(m, "landing", "stairc", "south", label="towpath")
    portal(m, "landing", "canteen", "south", label="towpath")
    m.entity("info_player_start", (0, 524, 6), angles="0 270 0")

def court(m):
    # Sides and back of a narrow ganghof. At the stair entrance the
    # sky and the crown of the tree form the first vanishing point.
    b = m.structural
    b((-700, -1050, -32), (1200, -24, 0), sides(top=Surface(SLABS, .29, .29)))
    b((-700, -1050, 0), (-621, -24, 632), DRY, 32)
    b((1140, -1050, 0), (1200, -24, 632), DRY, 32)
    b((-621, -1050, 0), (1140, -846, 632), BRICK, 32)
    b((-700, -24, 324), (1200, 70, 788), DRY, 32)
    b((-700, -1050, 632), (-686, -24, 948), SKY, 64)
    b((1186, -1050, 632), (1200, -24, 948), SKY, 64)
    b((-686, -1050, 632), (1186, -1034, 948), SKY, 64)
    b((-700, 52, 788), (1200, 70, 948), SKY, 64)
    b((-700, -24, 788), (-686, 52, 948), SKY, 64)
    b((1186, -24, 788), (1200, 52, 948), SKY, 64)
    b((-700, -1050, 948), (1200, 70, 972), SKY, 64)

    # North has a full attic. The street wing presents five storeys
    # to the canal. The rear flats stop at four and share a tin roof.
    for face, start, n, bays, storeys, pattern in (
            ("east", (-621, -846, 0), 822, 5, 4, "002"),
            ("west", (1140, -24, 0), 822, 5, 4, "002"),
            ("north", (1140, -846, 0), 1761, 10, 4, "001"),
            ("south", (-621, -24, 0), 1761, 10, 5, "002")):
        e = Elevation(m, start, face)
        d = e.band
        highest = 788 if storeys == 5 else 632
        lower = 324 if face == "south" else 0
        for level in range(lower//160, storeys):
            a, z = max(level*160, lower), min(level*160+160, highest)
            for j in range(bays):
                l, r = round(j*n/bays), round((j+1)*n/bays)
                code = "c"
                if pattern == "002" and ((face == "south" and j in (0, 3, 8))
                                         or (face != "south" and j in (1, 3))):
                    code = "e"
                if face == "east" and level == 2 and j == 2:
                    code = "k"
                d(l, r, 0, 2, a, z, e.front(fit(CT+pattern+code), DRY), 24)
                if face == "north" and level in (1, 2) and j in (2, 7):
                    e.balcony((l+r)//2, a+3, 131)
            d(0, n, 2, 6, a+2, a+9, LIME, 32)
        if face != "south":
            d(0, n, 2, 8, 0, 25, BASE)
        for j in ([1, bays-1] if bays == 10 else [2]):
            e.pipes(round(j*n/bays), highest-10)
        d(0, n, 2, 10, highest-23, highest-12, LIME)
        d(-4, n+4, 1, 18, highest-12, highest-6, CORNICE)
        d(-7, n+7, -5, 21, highest-6, highest, ZINC)
        rear = 143 if face == "north" else 43
        e.pitch(-8, n+8, -rear, 13, highest, 66 if rear == 143 else 34,
                58 if rear == 143 else 23, SEAM)
        for u in ((241, 1051, 1412) if bays == 10 else (411,)):
            e.stack(u, -rear//2, highest, height=116 if rear == 143 else 90)
        m.finish()

    # A continuous gallery. The broad landing at the head of the
    # outside stair gives two people space to pass with a wash tub.
    for x0, x1, y0, y1 in ((-621, 1140, -184, -24), (-621, -484, -720, -184),
                           (1000, 1140, -720, -184), (-621, 1140, -846, -720),
                           (799, 1000, -720, -615)):
        b((x0, y0, 145), (x1, y1, UP), sides(CONC, bottom=WASH, top=STONEWARE))
    stairs(m, "y", -295, -615, 840, 978, 0, UP, 20, decking=IRONSTEP, handrail=848, outer=True, overlap=7, square_ends=True)
    rail(m, "y", -295, -615, 970, 4, UP+4, posts=5, color=IRON, wood=False)
    for axis, u, v, at, posts in (("x", -478, 995, -178, 12), ("y", -714, -178, -490, 5),
                                   ("x", -486, 795, -726, 10), ("y", -726, -621, 805, 2),
                                   ("y", -608, -178, 1006, 4)):
        rail(m, axis, u, v, at, UP, posts=posts, color=IRON)
    for x, y in ((-489, -720), (-489, -450), (-489, -175), (-255, -175), (128, -175),
                 (383, -175), (665, -175), (998, -175), (1005, -435), (1005, -721),
                 (808, -720), (529, -720), (183, -720), (-195, -720)):
        t = m.trim
        t((x-12, y-12, 0), (x+12, y+12, 19), BASE)
        t((x-8, y-8, 19), (x+8, y+8, 26), STEEL)
        t((x-5, y-5, 26), (x+5, y+5, 132), IRON)
        t((x-9, y-9, 132), (x+9, y+9, 138), STEEL)
        t((x-15, y-15, 138), (x+15, y+15, 145), IRON)
    for y, x0, x1 in ((-175, -609, 1130), (-720, -609, 1130), (-622, 803, 1130)):
        m.trim((x0, y-4, 136), (x1, y+4, 145), STEEL)
    for x in (-489, 1005):
        m.trim((x-5, -715, 136), (x+5, -181, 145), STEEL)
    m.finish()

def flights(m):
    t = m.trim
    # Half landing. The inside balustrades run past each other at
    # different heights so there is no exposed slot above the first run.
    m.structural((-655, 222, 63), (-434, 562, 80), sides(CONC, top=STONEWARE))
    stairs(m, "x", -254, -434, 416, 551, 0, 80, 10, STAIR, 424, outer=True, overlap=7)
    stairs(m, "x", -434, -254, 233, 368, 80, UP, 10, STAIR, 360, outer=True, overlap=7)
    rail(m, "x", -434, -254, 543, 4, 84, 4)
    rail(m, "x", -434, -254, 241, 84, UP+4, 4)
    rail(m, "y", 228, 556, -650, 80, posts=5)
    rail(m, "x", -649, -437, 226, 80, posts=3)
    rail(m, "x", -649, -437, 558, 80, posts=3)
    rail(m, "y", 368, 578, -248, UP, posts=4)
    rail(m, "x", -669, -253, 580, UP, posts=6)
    rail(m, "x", -669, -249, 204, UP, posts=6)
    # A solid newel under the balustrade. It is too narrow to have a
    # walkable floor between both flights.
    t((-434, 380, 0), (-254, 404, 85), PLASTER)
    for x in (-637, -463):
        for y in (237, 543):
            t((x-11, y-11, 0), (x+11, y+11, 63), CONC)
    m.finish()
    head(m, 0, -24, 91, 1, base=87, rise=31, width=10, outside=True, body=LIME)
    for x in (-96, 96):
        t((x-5, -32, 0), (x+5, 0, 80), STONE)
        t((x-9, -34, 0), (x+9, 4, 12), GRANITE)
    m.finish()


def joinery(m):
    t = m.trim
    # One thin pane per opening with a painted frame either side. Keep
    # the panes as brush entities so VBSP never seals a room with glass.
    glass = Surface("glass/glasswindow007a", .19, .19)
    panes = []
    for l, r, a, z in ((-577, -443, 38, 112), (-368, -232, 38, 112),
                        (209, 334, 44, 114), (515, 635, 44, 114), (880, 951, 44, 114),
                        (1042, 1128, 69, 122), (-571, -487, 208, 272), (-394, -310, 208, 272),
                        (197, 277, 200, 274), (363, 443, 200, 274), (503, 583, 200, 274),
                        (913, 985, 200, 274), (1060, 1132, 200, 274)):
        panes.append(m.brush((l, -14, a), (r, -12, z), sides(ND, south=glass, north=glass)))
        t((l-6, -31, a-5), (r+6, 5, a), LIME)
        for x in (l+1, (l+r)//2, r-1):
            t((x-2, -17, a), (x+2, -8, z), TRIM)
        for h in (z-17, a+2, z-2):
            t((l, -18, h-2), (r, -7, h+2), TRIM)
    m.entity("func_brush", children=panes, solidity=2, spawnflags=2)
    for x in (163, 177):
        for y in (370, 425):
            t((x-5, y, UP), (x+5, y+5, 272), PINE)
        t((x-5, 375, 269), (x+5, 425, 274), PINE)
    for x in (762, 818):
        t((x-3, -30, UP), (x+3, 4, 269), TRIM)
    t((759, -30, 269), (821, 4, 275), TRIM)
    for name, at, yaw, skin in (("dorm", (170, 377, 214), 0, 1),
                                ("malin", (813, -12, 214), 90, 2)):
        m.prop(CITY+"door01_left", at, yaw, kind="door_rotating", name="ls_"+name,
               spawnflags=2048 | 8192, hardware=1, skin=skin, speed=104,
               distance=91, returndelay=-1)
    # Worn brass push on the jamb beside Malin's door.
    t((829, -31, 209), (842, -24, 230), PINE)
    m.entity("func_button", (835, -33, 219), targetname="ls_call", wait=1, sounds=0,
             spawnflags=1025, children=[m.brush((831, -35, 214), (839, -31, 224), ZINC)])
    m.finish()

def commons(m):
    t = m.trim
    for x0, y0, x1, y1 in ((-126, -594, 57, -585), (-126, -438, 57, -429),
                            (-126, -585, -117, -438), (48, -585, 57, -438)):
        t((x0, y0, 0), (x1, y1, 13), STONE)
    t((-117, -585, 0), (48, -438, 9), "nature/dirtfloor001a")
    m.prop("props_foliage/tree_deciduous_01a", (-32, -511, 8), 17)
    t((143, 391, 40), (204, 569, 44), TIMBER)
    t((962, 214, 39), (1017, 540, 43), STEEL)
    enamel(m, "porter", (155, 478, 124), "west", 105, 22, thickness=7)
    enamel(m, "gallery", (-133, 320, 79), "east", 96, 22, thickness=5)
    enamel(m, "cant", (751, -35, 128), "south", 84, 18, thickness=11)
    m.finish()

def lighting(m):
    m.entity("light_environment", (53, -367, 538), angles="0 142 0", pitch=-47,
             _light="255 226 181 552", _ambient="170 196 231 137", _lightHDR="-1 -1 -1 1",
             _ambientHDR="-1 -1 -1 1", _lightscaleHDR=1, _AmbientScaleHDR=1, SunSpreadAngle=3)
    m.entity("env_tonemap_controller", (64, 222, 50), targetname="city_tone")
    m.entity("env_soundscape", (23, -310, 88), soundscape="d1_trainstation.QuietCourtyard", radius=1460)
    for at in ((0, 452, 81), (720, 409, 74), (-115, 386, 226), (785, 179, 212)):
        m.entity("env_soundscape", at, soundscape="d1_trainstation.Appartments", radius=558)
    for at in ((0, 325, 66), (-514, 318, 147), (728, 349, 42), (149, -480, 69),
               (808, -95, 226), (-43, 341, 224), (398, 374, 214), (904, 299, 212)):
        m.entity("env_cubemap", at, cubemapsize=0)
    for x, y, h, c, power, radius in (
            (-33, 482, 144, WARM, 205, 346), (-30, 158, 144, WARM, 147, 294),
            (-418, 109, 144, PUBLIC, 95, 300), (312, 463, 144, WARM, 224, 331),
            (283, 108, 144, NEUTRAL, 107, 250), (593, 467, 144, WARM, 248, 438),
            (832, 467, 144, WARM, 215, 369), (660, 158, 144, WARM, 185, 313),
            (1090, 258, 144, NEUTRAL, 225, 402), (1090, 524, 144, NEUTRAL, 159, 320),
            (-517, 405, 300, WARM, 326, 476), (-418, 98, 300, NEUTRAL, 132, 300),
            (-91, 457, 300, WARM, 174, 365), (48, 138, 300, WARM, 145, 330),
            (411, 392, 300, WARM, 237, 449), (345, 125, 300, WARM, 128, 355),
            (882, 229, 300, WARM, 165, 392), (912, 529, 300, PUBLIC, 194, 363)):
        m.prop(CITY+"lamp_bell_on", (x, y, h-17), 0, solid=0)
        m.lamp((x, y, h-39), c, power, radius)
    for x, y, yaw in ((-155, -26, 270), (657, -26, 270), (753, -843, 90),
                      (-221, -843, 90), (1135, -318, 180)):
        m.prop(CITY+"light_cagelight02_on", (x, y, 116), yaw, solid=0)
        v = (0, -21) if yaw == 270 else (0, 21) if yaw == 90 else (-21, 0)
        m.lamp((x+v[0], y+v[1], 104), WARM, 98, 280)

def routes(m):
    for x, y in ((0, 537), (0, 378), (88, 307), (219, 307), (0, 245), (0, 101), (0, -111),
                 (-230, 480), (-209, 309), (-234, 114), (-464, 114),
                 (218, 135), (339, 135), (532, 126), (751, 121), (915, 123),
                 (747, 332), (765, 539), (913, 336), (908, 542),
                 (1085, 125), (1088, 319), (1086, 513), (274, 307), (333, 455),
                 (-504, -107), (-306, -107), (259, -107), (517, -107), (743, -99), (1007, -96),
                 (-337, -281), (-64, -281), (190, -297), (468, -302), (730, -275), (886, -244),
                 (1062, -299), (1064, -532), (1065, -788), (875, -785), (688, -785),
                 (469, -762), (244, -772), (-43, -771), (-265, -760), (-554, -774),
                 (-549, -498), (-550, -244), (-301, -527), (191, -527), (472, -531),
                 (717, -531)):
        m.node(x, y, 6)
    for x, y in ((-185, 301), (-28, 452), (92, 400), (59, 278), (-21, 108), (-169, 103),
                 (-390, 108), (-549, 109), (236, 105), (465, 111),
                 (-3, -103), (-257, -89), (-542, -102), (-545, -339), (-543, -535),
                 (-532, -776), (-303, -776), (-80, -776), (150, -776), (388, -776),
                 (613, -776), (894, -681), (1074, -771), (1060, -552), (1066, -317),
                 (1056, -96), (796, -99), (580, -99), (328, -97), (180, -105)):
        m.node(x, y, UP+6)
    for x, y, h in ((-270, 482, 8), (-364, 482, 50), (-536, 485, 80),
                    (-536, 302, 80), (-395, 303, 105), (-306, 303, 144),
                    (905, -341, 18), (905, -433, 72), (905, -532, 120),
                    (905, -609, 160)):
        m.node(x, y, h+6)
    # Keep a straight link either side of the door. Door state is
    # checked at run time. Angled traces cut the jamb and can leave
    # the whole room disconnected.
    for x, y in ((240, 399), (419, 393), (552, 365), (801, 75),
                 (872, 262), (883, 480), (1055, 516)):
        m.node(x, y, UP+6)


def landing_c():
    m = District("sky_day01_04")
    north_wing(m)
    court(m)
    flights(m)
    joinery(m)
    commons(m)
    lighting(m)
    routes(m)
    return m
