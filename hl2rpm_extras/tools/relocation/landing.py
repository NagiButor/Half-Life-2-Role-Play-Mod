"""Stair C on the towpath. Arrival hall, night porter's window, canteen,
shared rooms and the inner court of a former tenement.

The two pavement doors land in the same house. A ring passage connects
them at grade. The upper doors face a gallery, reached from the front
stair and from an iron return in the laundry yard.
"""
from __future__ import annotations

from architecture import (District, Surface, CLIP, ND, SKY, fit, fitted_panel, sides, out, wall,
                          SILL, window_cuts)
from civic import enamel, stairs
from doorways import portal
from house_gallery import arcade, fanlight, handrails, inhabited, light_well
from canteen_view import openings, street_view
from facades import Elevation, SEAM
from foundry import path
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
BACKSPLASH = "tile/tilewall009g"
STONEWARE = "tile/tilefloor011a"
IRONSTEP = "metal/metalfloor007a"
UP = 160

HALL_WINDOWS = ((-577, -443, 38, 112), (-368, -232, 38, 112), (209, 334, 44, 114),
                (515, 635, 44, 114), (880, 951, 44, 114), (1042, 1128, 69, 122))
UPPER_WINDOWS = ((-571, -487, 208, 272), (-394, -310, 208, 272), (197, 277, 200, 274),
                 (363, 443, 200, 274), (503, 583, 200, 274), (913, 985, 200, 274),
                 (1060, 1132, 200, 274))


def fixed(m, mdl, at, yaw=0, *, solid=6, **kwargs):
    m.prop(mdl, at, yaw, kind="dynamic_override", solid=solid, **kwargs)


def loose(m, mdl, at, yaw=0):
    m.prop(mdl, at, yaw, kind="physics", spawnflags=1)


def north_wing(m):
    b = m.structural
    # The tiled part of the arcade is on the centre line of the gate.
    for x0, x1, floor in ((-700, -160, SLABS), (-160, 162, STONEWARE),
                          (162, 411, BOARD), (981, 1200, GREEN)):
        b((x0, -24, -32), (x1, 674, 0), sides(top=Surface(floor, .21, .21)))
    # Sixteen-unit modules on one grid. Keep the border a single tile
    # wide where residents cut through from the quay to the yard.
    for x0, x1, variant, unit in ((411, 672, "a", .25), (672, 688, "d", .125),
                                  (688, 816, "c", .125), (816, 832, "d", .125),
                                  (832, 981, "a", .25)):
        tile = Surface("tile/tilefloor010"+variant, unit, unit)
        b((x0, -24, -32), (x1, 674, 0), sides(top=tile))

    # 144 clear at grade. A rectangular stairwell punches the slab.
    for x0, x1, y0, y1, mat in (
        (-700, -254, -24, 210, STONEWARE), (-700, -254, 574, 674, SLABS),
        (-254, 162, -24, 674, STONEWARE),
        (162, 636, -24, 674, BOARD), (636, 1200, -24, 674, TIMBER),
    ):
        b((x0, y0, 144), (x1, y1, UP), sides(CONC, top=mat, bottom=CEILING))
    b((-700, -24, 300), (1200, 674, 324), sides(BRICK, bottom=CEILING))
    upper = Surface(SKIRT, .28125, 140/512, sy=UP*512/140)
    light_well(m, PLASTER, WASH, upper)
    glaze = Surface(BACKSPLASH, .1875, .1875)
    b((1176, 0, 0), (1200, 650, 96), sides(WASH, west=glaze))
    b((1176, 0, 96), (1200, 650, 300), WASH)
    # 10 HU between the return and both movable leaves.
    b((-700, 650, 0), (433, 674, 144), WASH)
    openings(m,WASH,glaze)
    b((-700, 650, UP), (162, 674, 300), sides(WASH, south=upper))
    b((162, 650, UP), (1200, 674, 300), OCHRE)

    # Two cross-passages to the courtyard. The first was wide enough
    # for a cart. The right hand opening runs past the kitchen counter.
    court = sides(WASH, south=DRY)
    wall(m, "x", (-24, 0), -700, 1200, 0, 144, court,
         window_cuts(HALL_WINDOWS, (-91, 91, 0, 132), (700, 804, 0, 115)))
    wall(m, "x", (-24, 0), -700, 1200, UP, 300, sides(WASH, south=DRY, north=upper),
         window_cuts(UPPER_WINDOWS, (-74, 50, UP, 275), (759, 821, UP, 275)))
    # Porter, serving hall, scullery. Leave a 156 HU transverse route
    # behind the south row of windows so the block has no dead corridor.
    skirt = Surface(SKIRT, .28125, 144/512)
    painted = sides(WASH, east=skirt, west=skirt)
    wall(m, "y", (-160, -138), 0, 650, 0, 144, painted,
         [(69, 165, 0, 112), (400, 550, 0, 126)])
    wall(m, "y", (162, 182), 0, 650, 0, 144, painted,
         [(52, 209, 0, 119), (270, 344, 0, 106), (401, 559, 42, 107)])
    wall(m, "x", (224, 244), 182, 411, 0, 144, WASH, [(238, 336, 44, 107)])
    wall(m, "x", (192, 210), -676, -160, 0, 144, PLASTER)
    # Split the two perforated walls through the pass and staff door.
    # Retain plaster on the lodge face across the same plane.
    milk = Surface(MILK, .1875, .1875)
    for lo, hi in ((0, 96), (96, 144)):
        wall(m, "y", (411, 433), 0, 650, lo, hi,
             sides(WASH, east=glaze) if lo == 0 else WASH,
             [(52, 209, lo, min(119, hi)), (352, 432, max(lo, 67), min(117, hi))])
        wall(m, "y", (981, 997), 0, 616, lo, hi,
             sides(milk, east=glaze) if lo == 0 else WASH,
             [(73, 166, lo, min(109, hi)), (228, 526, max(lo, 40), min(111, hi))])

    # Residents above the hall. Rooms open inwards so the gallery and
    # the staircase stay clear during a conversation at either door.
    painted = sides(WASH, east=upper, west=upper)
    wall(m, "y", (162, 178), 0, 650, UP, 300, painted,
         [(55, 160, UP, 274), (370, 430, UP, 274)])
    wall(m, "x", (217, 233), 178, 636, UP, 300, WASH)
    wall(m, "y", (636, 654), 0, 650, UP, 300, OCHRE)
    wall(m, "x", (387, 403), 654, 1176, UP, 300, Surface(ROSE, .29, 140/512, sy=UP*512/140),
         [(828, 942, UP, 280)])
    wall(m, "y", (-255, -239), 0, 210, UP, 300, WASH,
         [(68, 148, UP, 265)])
    wall(m, "x", (192, 210), -676, -255, UP, 300, sides(PLASTER, north=upper))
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
    for face, start, n, bays, storeys in (
            ("east", (-621, -846, 0), 822, 5, 4),
            ("west", (1140, -24, 0), 822, 5, 4),
            ("north", (1140, -846, 0), 1761, 10, 4),
            ("south", (-621, -24, 0), 1761, 10, 5)):
        e = Elevation(m, start, face)
        d = e.band
        highest = 788 if storeys == 5 else 632
        inhabited(e, n, bays, storeys, DRY, BASE)
        # A thin rolled cornice fits in the 10 HU above the attic
        # casements. Never pull a whole row out of texture alignment.
        d(0, n, 2, 10, highest-10, highest-6, LIME)
        d(-4, n+4, 1, 18, highest-6, highest-3, CORNICE)
        d(0, n, 0, 21, highest-3, highest, ZINC)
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
        b((x0, y0, 145), (x1, y1, UP), sides(CONC, bottom=WASH, top=Surface(SLABS, .22, .22)))
    stairs(m, "y", -295, -615, 840, 978, 0, UP, 20, decking=IRONSTEP, outer=True, overlap=7, square_ends=True)
    arcade(m)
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
    stairs(m, "x", -254, -434, 416, 551, 0, 80, 10, STAIR, outer=True, overlap=7)
    stairs(m, "x", -434, -254, 233, 368, 80, UP, 10, STAIR, outer=True, overlap=7)
    handrails(m)
    # A solid newel under the balustrade. It is too narrow to have a
    # walkable floor between both flights.
    t((-434, 380, 0), (-254, 404, 85), PLASTER)
    for x in (-637, -463):
        for y in (237, 543):
            t((x-11, y-11, 0), (x+11, y+11, 63), CONC)
    m.finish()
    head(m, 0, -24, 91, 1, base=87, rise=31, width=10, outside=True, body=LIME)
    for x in (-96, 96):
        t((x-6, -32, 0), (x+6, 2, 80), STONE)
        t((x-9, -34, 0), (x+9, 4, 12), GRANITE)
    m.finish()


def door_guides(m, across, centre, front, back, hinge):
    """Splay the approach to a 50 HU opening for the standing 32 HU hull.

    A door leaf takes a few units on the hinge side. Ease the player
    past the raised trim without clipping the swing, AI or use traces.
    The closed leaf still seals the full width of the opening.
    """
    # Each side is continuous through the reveal. Separate triangles
    # leave a lip behind the player when walking diagonally out.
    for side in (-1, 1):
        inner = centre + side * (20 if side == hinge else 24)
        outer = centre + side * 47
        profile = [(inner, front), (outer, front-32), (outer, back+32), (inner, back)]
        if across == "y":
            profile = [(v, u) for u, v in profile]
        m.detail.append(m.prism("xy", profile, UP, UP+107, CLIP))


def joinery(m):
    t = m.trim
    # One thin pane per opening with a painted frame either side. Keep
    # the panes as brush entities so VBSP never seals a room with glass.
    fanlight(m)
    glass = Surface("glass/glasswindowbreak070a", .23, .23)
    panes = []
    for l, r, a, z in (*HALL_WINDOWS, *UPPER_WINDOWS):
        panes.append(m.brush((l, -14, a), (r, -12, z), sides(ND, north=glass)))
        t((l-6, -31, a-SILL), (r+6, 5, a), LIME)
        for x in (l+1, (l+r)//2, r-1):
            t((x-2, -17, a), (x+2, -8, z), TRIM)
        for h in (z-17, a+2, z-2):
            t((l, -18, h-2), (r, -7, h+2), TRIM)
    m.entity("func_brush", children=panes, solidity=2, spawnflags=2)
    # The hinge, door guides and resulting clear width stay unchanged.
    # Continuous jambs cover the entire thickness of the wall.
    for y in (370, 425):
        t((158, y, UP), (182, y+5, 269), PINE)
    t((158, 370, 269), (182, 430, 274), PINE)
    for x in (762, 818):
        t((x-3, -30, UP), (x+3, 4, 269), TRIM)
    t((759, -30, 269), (821, 4, 275), TRIM)
    # Hang both leaves on the room edge of their reveals. Let them rest
    # clear of the path from the flat. Both swing into the room.
    for name, at, yaw, skin in (("dorm", (182, 377, 214), 0, 1),
                                ("malin", (813, 4, 214), 90, 2)):
        m.prop(CITY+"door01_left", at, yaw, kind="door_rotating", name="ls_"+name,
               spawnflags=2048 | 8192, hardware=1, skin=skin, speed=136,
               distance=134, opendir=1, returndelay=-1)
    door_guides(m, "x", 790, -30, 4, 1)
    door_guides(m, "y", 400, 158, 182, -1)
    # Doorbell made from a salvaged switch. Keep its use trace clear
    # of the player clips around the jamb. Two hand-cut marks match
    # the signal you learn over the parcels line.
    t((839, -26, 207), (862, -24, 230), TIMBER)
    for x in (841, 844):
        slash = [(x, 216), (x+1, 216), (x+2, 222), (x+1, 222)]
        m.detail.append(m.prism("xz", slash, -26.3, -26, LIME, 4))
    m.prop("props_citizen_tech/firetrap_buttonpad", (854, -29, 218), 270, solid=0)
    m.prop("props_citizen_tech/firetrap_button01a", (854, -30, 218.75), 270,
           kind="dynamic", solid=0, parentname="ls_call")
    m.entity("func_button", (854, -30, 219), targetname="ls_call", wait=1, sounds=0,
             events=[out("OnPressed", "ls_knock1", "PlaySound")],
             spawnflags=1024, movedir="0 90 0", speed=12, lip=5,
             children=[m.brush((848, -34, 210), (860, -26, 226), ND)])
    m.finish()

def returns(m):
    """Two doors under the long gallery. Old menders' tally board to
    the west, the district's enamel return box on the east flat.
    The wall and the doors themselves remain solid and unbroken.
    """
    for key, model, x, z, w, h, depth in (
            ("board", "hooks", -242, 222, 22, 13, 6),
            ("box", "letters", 581, 213, 10, 13, 9)):
        m.prop(path("gantry_"+model), (x, -843.95, z), 180, solid=0)
        # Each clerk changed a bulb independently. The older warm fitting
        # lights the shears. The returns box is used after dark. Keep both
        # close to the paper, below the balcony braces and off the glass.
        m.prop(CITY+"light_cagelight02_on", (x, -843.96, 261), 90, solid=0)
        m.lamp((x, -822, 251), WARM if key == "board" else NEUTRAL, 33, 160)
        front = -844+depth
        m.entity("func_button", (x, front-1, z), targetname="hm_"+key,
                 wait=.85, spawnflags=1025, sounds=0, speed=6,
                 children=[m.brush((x-w, front-2, z-h), (x+w, front, z+h), ND)],
                 events=[out("OnPressed","hm_"+key+"_sound","PlaySound")])
        sound = "wood/wood_box_impact_soft2" if key == "board" else "metal/metal_box_impact_soft1"
        m.entity("ambient_generic", (x, front+2, z), targetname="hm_"+key+"_sound",
                 message="physics/"+sound+".wav", health=6, pitch=115 if key=="board" else 134,
                 pitchstart=115 if key=="board" else 134, radius=240, spawnflags=16 | 32)
    fixed(m, path("gantry_copy"), (-255.5,-840.64,227.66), 180, solid=0,
          name="hm_copy", StartDisabled=1, DisableBoneFollowers=1, disableshadows=1)


def commons(m):
    t = m.trim
    for x0, y0, x1, y1 in ((-126, -594, 57, -585), (-126, -438, 57, -429),
                            (-126, -585, -117, -438), (48, -585, 57, -438)):
        t((x0, y0, 0), (x1, y1, 13), STONE)
    t((-117, -585, 0), (48, -438, 9), "nature/dirtfloor001a")
    m.prop("props_foliage/tree_deciduous_01a", (-32, -511, 8), 17)
    t((151, 391, 40), (191, 569, 44), TIMBER)
    t((969, 228, 40), (1004, 526, 43), STEEL)
    enamel(m, "porter", (155, 478, 124), "west", 105, 22, thickness=7)
    enamel(m, "gallery", (-133, 320, 79), "east", 96, 22, thickness=5)
    enamel(m, "cant", (751, -35, 128), "south", 84, 18, thickness=11)
    m.finish()

def lodge(m):
    """Residents leave their papers at the grille and their cases on
    the bench. The ledger and the row of pigeonholes must be visible through
    the opening at an adult eye height from the queue."""
    t = m.trim
    # The gatekeeper can reach the hall through a side door. No moving
    # leaf in the queue. A bent rail guides traffic clear of the desks.
    for y in (400, 560):
        t((157, y-4, 44), (186, y+4, 107), PINE)
    for y in (422, 444, 514, 536):
        t((165, y-1, 44), (168, y+1, 102), IRON)
    t((156, 400, 102), (188, 560, 107), PINE)
    t((154, 398, 44), (168, 562, 46), PINE)
    for z in (55, 88):
        for y in (398, 562):
            t((151, y-3, z), (160, y+3, z+3), IRON)
    # Cabinet of two dozen pigeonholes on the far wall, under the list
    # of allocations. Some slots have telegrams awaiting collection.
    t((398, 426, 42), (411, 565, 119), PINE)
    for y in range(429, 565, 22):
        t((380, y-1, 42), (398, y+1, 119), TIMBER)
    for z in range(42, 120, 19):
        t((380, 427, z), (398, 563, z+2), TIMBER)
    for y, z in ((441, 63), (462, 82), (526, 44), (549, 63), (503, 101), (441, 82)):
        t((383, y-7, z), (397, y+7, z+3), LIME)
    t((379, 422, 119), (411, 568, 123), PINE)
    for y in (378, 584):
        t((138, y-4, 0), (162, y+4, 6), TIMBER)
        t((155, y-3, 6), (162, y+3, 38), TIMBER)
    for x in (237, 335):
        t((x-4, 221, 43), (x+4, 248, 111), PINE)
    t((226, 223, 43), (344, 248, 47), TIMBER)
    for z in (0, 160):
        # Simple kick plates, picture rails and door jambs. The old
        # paint follows the stair upwards instead of tiling at the lintels.
        for x, a, b in ((-138, 0, 69), (-138, 165, 400), (-138, 550, 650),
                        (159, 0, 52), (159, 209, 270), (159, 344, 650)) if z == 0 else (
                        (159, 0, 55), (159, 160, 370), (159, 430, 650)):
            t((x, a, z), (x+3, b, z+7), PINE)
    for y in (63, 167, 395, 551):
        t((-165, y-3, 0), (-133, y+3, 119 if y < 190 else 130), PLASTER)
    for y in (250, 565):
        t((-138, y-5, 133), (162, y+5, 142), LIME)
    t((-676, 596, 0), (-162, 650, 56), TIMBER)
    t((-676, 588, 54), (-162, 650, 59), PINE)
    # Fluted surround and the lower mail slot on the return table.
    t((259, 200, 0), (310, 224, 44), PINE)
    t((251, 194, 43), (318, 223, 47), TIMBER)
    m.finish()
    fixed(m, HOUSE+"furniture_desk01a", (306, 628, 20), 270)
    loose(m, HOUSE+"furniture_chair01a", (300, 589, 21), 99)
    fixed(m, LAUNDRY+"controlroom_filecabinet002a", (204, 611, 35), 0)
    fixed(m, LAUNDRY+"controlroom_filecabinet002a", (204, 583, 35), 0)
    fixed(m, LAB+"clipboard", (178, 445, 44.6), 8, solid=0)
    loose(m, JUNK+"garbage_coffeemug001a", (184, 539, 47), -22)
    fixed(m, LAB+"desklamp01", (157, 554, 54), -72, solid=0)
    m.lamp((157, 539, 62), WARM, 23, 89)
    for y in (359, 294):
        fixed(m, CITY+"lockers001a", (397, y, 36), 180)
    fixed(m, CITY+"bench01a", (-118, 264, 20))
    loose(m, CITY+"suitcase001a", (-115, 241, 31), 88)
    fixed(m, CITY+"furnitureradiator001a", (-129, 609, 19))
    fixed(m, HOUSE+"radiator01a", (271, 11, 18), 90)
    loose(m, CITY+"suitcase001a", (-372, 611, 70), 9)
    loose(m, CITY+"suitcase001a", (-420, 628, 70), -14)
    loose(m, JUNK+"cardboard_box001a", (-200, 619, 72), 2)
    for x in (-467, -401, -335):
        m.prop(LAB+"lockers", (x, 637, UP), 270)
    # The house number repeats at the stairs so that it is visible
    # on the return from the wash room. Scuffed pine follows the wall,
    # keeping the shoes and cases clear of the swing of the doors.
    enamel(m, "bank_c", (-226, 646, 231), "south", 36, 36, thickness=4)
    t((-676, 648, UP), (159, 650, UP+7), PINE)
    t((-676, 646, 288), (162, 650, 293), LIME)
    t((-676, 643, 293), (162, 650, 300), TRIM)
    for x0,x1 in ((-238,-78),(54,162)):
        t((x0, 0, UP), (x1, 3, UP+7), PINE)
    t((-238, 0, 289), (162, 5, 296), LIME)
    # At the gallery entrance the residents use the two
    # window returns for their pot plants.
    for x,y,angle in ((707,-48,241), (663,-54,277), (-518,-52,247)):
        fixed(m, JUNK+"terracotta01", (x,y,159.92), angle)
        m.prop("props_foliage/ferns03", (x,y,171), angle, solid=0,
               disableshadows=1, fademindist=761, fademaxdist=1162)
    fixed(m, CITY+"bench01a", (27, 628, UP+20), 270)
    fixed(m, CITY+"furnitureradiator001a", (149, 524, UP+19), 180)
    m.finish()

def tariff(m):
    """One captive strip behind a window in the serving hatch.

    The public face is west. From the queue the numbers run from high
    to low Y in steps of 16. At rest the 5 is centred over y=296. There
    is room for the full travel behind both fixed plates, with a gap
    between the strip and the face. Do not stack four coplanar skins.
    """
    t = m.trim
    shop = "city27/rail/meal_"
    t((979, 236, 113), (981, 374, 135), IRON)
    for u, v in ((236, 238), (372, 374)):
        t((976, u, 113), (979, v, 135), ZINC)
    # Do not merge the cover into the world. Otherwise VRAD exposes
    # only the initial numeral when it bakes the moving strip, leaving
    # every other number in permanent shadow after the first change.
    cover = []
    for u, v, key in ((236, 289, "tokens"), (303, 374, "soup")):
        cover.append(m.brush((974, u, 113), (976, v, 135),
                             sides(IRON, west=fit(shop+key, 512, 256)), 4))
    for a, b in ((113, 116), (132, 135)):
        cover.append(m.brush((974, 289, a), (976, 303, b), ZINC, 4))
    m.entity("func_brush", (975, 305, 124), children=cover, solidity=1,
             disableshadows=1, disableshadowdepth=1)
    # A carbon under the two screws at the token end. Never mask the
    # sliding numerals or the serving hatch. The kitchen pins it up only
    # when the player actually leaves the witness return here.
    note = m.brush((973, 251, 87), (974, 273, 116),
                   sides(ZINC, west=fit("city27/rail/vacancy_return")), 4)
    m.entity("func_brush", (973.5, 262, 101.5), targetname="ls_return23", children=[note],
             startdisabled=1, solidity=1, disableshadows=1, disableshadowdepth=1)
    strip = m.brush((976.5, 272, 113), (978.5, 336, 135),
                    sides(IRON, west=fit(shop+"strip", 512, 256)), 4)
    m.entity("func_movelinear", (977.5, 304, 124), targetname="ls_tariff", children=[strip],
             startposition=.666667, movedir="0 90 0", movedistance=48, speed=75,
             spawnflags=8, disableshadows=1, disableshadowdepth=1)
    m.finish()


def canteen(m):
    t = m.trim
    # Allocate the left of the hall to people eating and leave the
    # centre aisle in line with the rear door for those cutting through.
    # A low rail has one break for collecting the pot and one at trays.
    for y in (540, 316):
        fixed(m, LAUNDRY+"cafeteria_table001a", (550, y, 15.375))
        for x in (511, 589):
            fixed(m, LAUNDRY+"cafeteria_bench001a", (x, y, 9.65))
    loose(m, JUNK+"garbage_newspaper001a", (548, 573, 32.4), 9)
    loose(m, JUNK+"garbage_coffeemug001a", (562, 551, 33.75), 9)
    m.prop(path("wash_trays"), (550, 522, 30.7), 7, solid=0)
    loose(m, JUNK+"garbage_milkcarton002a", (541, 264, 39.3), 28)
    loose(m, HOUSE+"pot02a", (560, 298, 33.9), 29)
    loose(m, JUNK+"garbage_metalcan002a", (556, 319, 34.6), 6)
    for y in (208, 506):
        m.prop("props_silo/handrail_singlespan_128", (824, y, 0))
    # Keep the jambs inside the opening and the tray rails clear of
    # the slab. Carry the underside brackets out to both rail feet.
    for y in (231, 450, 523):
        t((974, y-3, 43), (1001, y+3, 102), IRON)
    t((974, 228, 102), (1001, 526, 111), STEEL)
    for y in (298, 304, 415, 421):
        t((982, y-1, 43), (985, y+1, 102), IRON)
    for x in (960, 965):
        t((x-1.5, 231, 41), (x+1.5, 522, 44), ZINC)
    for y in (237, 390, 518):
        t((958, y-3, 34), (981, y+3, 37), STEEL)
        t((958, y-3, 37), (967, y+3, 41), STEEL)
    enamel(m, "return_tray", (978, 492, 124), "west", 69, 17, thickness=3)
    enamel(m, "staff", (978, 119, 124), "west", 85, 19, thickness=3)
    # The Civil Protection notice is visible from the public side of
    # the return, opposite the layers of household ads by the tables.
    t((980, 568, 42), (981, 604, 114),
      sides(IRON, west=fit("props/paperposter003a", 256, 512)), 8)
    for x0, x1, spans in (
            (433, 435, ((0, 52), (209, 352), (432, 648))),
            (979, 981, ((0, 73), (166, 228), (526, 568), (604, 616))),
            (997, 999, ((0, 73), (166, 228), (526, 616))),
            (1174, 1176, ((0, 648),))):
        for left, right in spans:
            t((x0, left, 94), (x1, right, 96), STONE)
    for a, b in ((433, 480), (648, 856), (1024, 1176)):
        t((a, 648, 94), (b, 650, 96), STONE)
    m.entity("infodecal", (915, 487, 1), texture="overlays/rationpapers03")
    m.finish()

    tariff(m)

    # Kettle, two pots on the hot side, stack of returned tin cups on
    # the cold side. Keep the two clear staff paths along the scullery.
    m.prop(LAUNDRY+"kitchen_fridge001a", (1144, 600, 0), 180)
    m.prop(LAUNDRY+"kitchen_stove001a", (1150, 368, 0), 180)
    fixed(m, LAUNDRY+"kitchen_shelf002a", (1153, 193, 0), 180)
    fixed(m, LAUNDRY+"kitchen_counter001a", (1139, 302.5, 20), 180)
    fixed(m, LAUNDRY+"kitchen_counter001b", (1139, 431.25, 20), 180)
    # Preserve the window to the yard and the path to the staff door.
    # The issue rack has three actual shelf tops at 12, 35.85 and 75.
    fixed(m, LAUNDRY+"kitchen_shelf001a", (1158, 40, 0), 180)
    for y in (23, 29, 35):
        fixed(m, JUNK+"garbage_metalcan001a", (1151, y, 39.65), 9, solid=0)
    fixed(m, JUNK+"garbage_glassbottle003a", (1152, 54, 44), 23, solid=0)
    fixed(m, CITY+"metalpot001a", (1158, 29, 82), 72, solid=0)
    fixed(m, HOUSE+"pot01a", (1153, 52, 80.15), 106, solid=0)
    fixed(m, HOUSE+"sinkkitchen01a", (1155, 514, 17.875), 180)
    # The boiling rings are 40.9 high, the adjacent griddle is at
    # 46.95. Use their separate heights, not the bounding box of both.
    loose(m, CITY+"metalpot001a", (1145, 354, 47.79), 33)
    loose(m, CITY+"metalpot002a", (1148, 386, 48.45), -96)
    loose(m, HOUSE+"pot01a", (1129, 300, 45.06), 100)
    loose(m, JUNK+"garbage_milkcarton001a", (1130, 282, 48), -20)
    loose(m, JUNK+"cardboard_box002a", (1136, 101, 12.1), -8)
    for y in (467, 509):
        loose(m, JUNK+"garbage_coffeemug001a", (987, y, 46), y)
    fixed(m, CITY+"metalpot001a", (989, 268, 49.875), 106)
    fixed(m, LAB+"clipboard", (988, 316, 43.1), 7, solid=0)
    m.prop(path("wash_trays"), (989, 487, 43), solid=0)
    m.prop(path("kitchen_canopy"), (1176, 368, 98), solid=0)
    m.prop(CITY+"gasmeter001a", (1168.5, 141, 46), 180)
    fixed(m, CITY+"furnitureradiator001a", (532, 11, 19), 90)
    fixed(m, CITY+"furnitureradiator001a", (912, 12, 19), 90)
    m.finish()

def upstairs(m):
    t = m.trim
    # Beds, sprung mattresses and personal lockers are separate parts
    # of the same model set. The nearest lower berth still has its tag.
    for x in (258, 403, 547):
        fixed(m, "props_forest/bunkbed", (x, 577, UP))
        fixed(m, "props_forest/bunkbed2", (x, 577, UP), solid=0)
        if x == 258:
            # One personal box, shared by both house entrances. Restock
            # would destroy a player's belongings after a long absence.
            m.entity("prop_loot_container", (x, 506, 173), angles="0 90 0",
                     targetname="ls_box617", model="models/props_forest/footlocker01_closed.mdl",
                     solid=6, restock_hours=0, loot_items="c27_fold",
                     loot_displayname="Locker 617")
        else:
            fixed(m, "props_forest/footlocker01_closed", (x, 506, 173), 90)
    for x in (330, 476):
        m.prop(LAB+"lockers", (x, 635, UP), 270)
    t((246, 524, 186), (270, 529, 198), LIME)
    enamel(m, "lower617", (258, 522, 192), "south", 23, 10, thickness=2)
    enamel(m, "bunks", (154, 400, 283), "west", 72, 14, thickness=8)
    fixed(m, HOUSE+"furniture_desk01a", (351, 255, 180), 90)
    loose(m, HOUSE+"furniture_chair03a", (374, 293, 181), -110)
    loose(m, JUNK+"garbage_newspaper001a", (369, 254, 202), -15)
    loose(m, JUNK+"garbage_coffeemug001a", (326, 267, 204), -14)
    loose(m, CITY+"suitcase001a", (503, 595, 171), 91)
    fixed(m, CITY+"furnituredrawer001a", (618, 400, 180), 180)
    fixed(m, LAB+"citizenradio", (613, 398, 201), 180)
    loose(m, JUNK+"shoe001a", (299, 536, 165), 127)
    loose(m, JUNK+"shoe001a", (296, 526, 165), 158)
    fixed(m, CITY+"furnitureradiator001a", (513, 13, 179), 90)
    fixed(m, CITY+"bench01a", (295, 194, 180), 270)
    fixed(m, CITY+"bench01a", (405, 194, 180), 270)
    for x in (222, 357, 557):
        t((x-6, 207, 183), (x+6, 217, 246), PINE)
        for z in (230, 236):
            t((x-1, 201, z), (x+1, 207, z+2), IRON)
    washroom(m)
    m.entity("infodecal", (305, 471, UP+1), texture="decals/decalrug004a")
    m.entity("infodecal", (635, 353, UP+80), texture="decals/decal_posters006a")
    m.finish()


def washroom(m):
    """The cubicles are behind a tiled screen. A 53 unit aisle between
    the screen and the windows stays open with both beds made up."""
    t = m.trim
    pan = Surface(BACKSPLASH, .1875, .1875, sy=UP/.1875)
    planks = Surface("wood/woodwall050a", .238, .231)
    # The two old WCs face away from the washroom door. Pull their wall
    # forward to hide the waste stack and meet the back of the cisterns.
    t((-676, 52, UP), (-668, 192, 256), sides(WASH,east=pan))
    for y in (87,155):
        fixed(m, CITY+"furnituretoilet001a", (-655.5, y, 206.86))
    for y in (53,121):
        t((-668,y-1.42,170),(-614,y+1.42,247),planks)
        t((-614,y-1.86,UP),(-610,y+1.86,249),TRIM)
        t((-668,y-1.73,247),(-614,y+1.73,249),TRIM)
    # A return to the stair enclosure. Only the solid wall above the
    # gallery seals the stair. The short screen casts its own shadow.
    t((-557,92,UP),(-551,192,256),pan,12)
    t((-558,91,256),(-550,192,259),LIME)
    t((-556,90,UP),(-552,92,256),TRIM)
    t((-668,190,UP),(-557,192,256),pan)
    # Each tap stands clear of its branch pipe. One run of glazed tile
    # continues around the risers beside the door.
    t((-551,190,UP),(-255,192,256),pan,12)
    t((-551,189,256),(-255,192,259),LIME)
    t((-258,148,UP),(-255,190,256),pan)
    t((-259,148,256),(-255,189,259),LIME)
    for x in (-338,-427,-516):
        m.prop(CITY+"furnituresink001a",(x,179.5,182.34),270)
    m.prop(path("drying_supply"),(-427,190,UP),solid=0)
    # A projecting shelf between the basins. It carries the two cups
    # without touching either downfeed or the porcelain below.
    t((-485,179,209),(-447,190,211),TIMBER)
    for x in (-480,-452):
        brace = [(188,201),(188,203),(182,209),(180,209)]
        m.detail.append(m.prism("yz",brace,x-1,x+1,IRON,4))
        t((x-1,188,201),(x+1,190,209),IRON)
    loose(m,JUNK+"garbage_coffeemug001a",(-455,185,214),-9)
    loose(m,JUNK+"garbage_coffeemug001a",(-474,184,214),61)
    loose(m, JUNK+"metalbucket01a", (-370, 168, 168), -1)
    loose(m, JUNK+"metalbucket01a", (-398, 155, 168), 61)
    # The hinge and ironwork are gone. Keep the deep painted casing.
    for y in (68,145):
        t((-258,y,UP),(-236,y+3,262),TRIM)
    t((-258,68,262),(-236,148,265),TRIM)
    for a,b in ((-676,-557),(-551,-258)):
        t((a,0,UP),(b,2,UP+6),TIMBER)
    enamel(m,"wash",(-233,108,278),"east",82,16,thickness=6)
    m.finish()

    # The day shift sleeps behind the pulley window, the other berth
    # is a mattress stowed on the floor. Shoes face the washbasins.
    m.prop(path("drying_cot"),(-350,23,UP))
    fixed(m, CITY+"furnituremattress001a",(-511,25,163.24),90)
    m.prop(path("drying_airer"),(-440,0,227),180,solid=0)
    m.prop(path("drying_towels"),(-440,0,227),180,solid=0)
    fixed(m, path("drying_jacket"),(-551,124,233),90,solid=0,name="ls_dry",
          DisableBoneFollowers=1,disableshadows=1)
    for x,y,yaw in ((-464,43,111),(-453,36,91),(-423,28,64),(-414,23,62)):
        fixed(m,JUNK+"shoe001a",(x,y,164.92),yaw,name="ls_dry",solid=0)
    fixed(m,path("quay_jar"),(-436,39,163.22),88,solid=0,name="ls_dutyjar",
          StartDisabled=1,DisableBoneFollowers=1,disableshadows=1)
    # The other rack is beside the entrance. It fills up on the day
    # the Civil Protection unit starts checking names at the bridge.
    m.prop(path("drying_airer"),(-255,34,227),270,solid=0)
    fixed(m,path("drying_towels"),(-255,34,227),270,solid=0,name="ls_indoors",
          StartDisabled=1,DisableBoneFollowers=1,disableshadows=1)
    m.prop(CITY+"light_cagelight02_on",(-676,29,249),0,solid=0)
    m.lamp((-642,38,243),WARM,43,168)
    m.entity("env_cubemap",(-441,86,210),cubemapsize=0)
    m.entity("infodecal",(-327,125,UP+1),texture="decals/decalrug005a")
    m.finish()


def flat(m):
    # Malin has stopped unpacking. The near half of the table is kept
    # clear for callers. In the back room a small bench faces the wall.
    t = m.trim
    fixed(m, HOUSE+"furniture_couch01a", (684, 231, UP+22))
    fixed(m, CITY+"furnituretable003a", (748, 230, UP+11), 5)
    loose(m, JUNK+"garbage_newspaper001a", (750, 245, 184), 19)
    fixed(m, HOUSE+"furniture_lamp01a", (681, 307, 194))
    m.lamp((693, 308, 225), WARM, 35, 165)
    fixed(m, CITY+"furnitureshelf001a", (762, 372, 204), 90)
    fixed(m, CITY+"furniturefridge001a", (1162, 315, 197), 180)
    fixed(m, CITY+"furniturestove001a", (1154, 201, 180), 180)
    fixed(m, CITY+"furnituresink001a", (1161, 138, 183), 180)
    loose(m, HOUSE+"pot01a", (1153, 206, 206), 31)
    fixed(m, CITY+"furnituretable002a", (1023, 126, 178), 0)
    loose(m, HOUSE+"furniture_chair03a", (1057, 143, 181), 161)
    loose(m, HOUSE+"furniture_chair03a", (989, 112, 181), -7)
    loose(m, JUNK+"garbage_coffeemug001a", (1036, 115, 200), 49)
    loose(m, JUNK+"garbage_glassbottle001a", (1022, 151, 207), 73)
    fixed(m, CITY+"furnitureradiator001a", (938, 11, 179), 90)
    fixed(m, CITY+"furniturebed001a", (733, 580, 178))
    fixed(m, CITY+"furnituremattress001a", (733, 580, 174), solid=0)
    fixed(m, HOUSE+"furniture_cabinetdrawer02a", (669, 461, 199))
    fixed(m, HOUSE+"furniture_desk01a", (1020, 628, 180), 270)
    loose(m, HOUSE+"furniture_chair01a", (1014, 579, 181), 118)
    fixed(m, CITY+"light_magnifyinglamp02", (1042, 638, 200), 180)
    m.lamp((1040, 609, 228), NEUTRAL, 33, 153)
    loose(m, CITY+"tools_pliers01a", (1003, 622, 201), -39)
    loose(m, CITY+"tools_wrench01a", (1017, 624, 201), 16)
    fixed(m, CITY+"frame002a", (842, 648, 231), 270, solid=0, skin=3)
    # In this flat the board that used to hold the exchange numbers is
    # pinned above the work light. The other half of the pair is still
    # connected to the bag room.
    t((937, 646, 216), (989, 650, 264), PINE)
    t((940, 644, 219), (986, 646, 261), sides(OCHRE, south=fit("props/papermap002a", 256, 256)))
    for x in (928, 933):
        t((x, 646, 160), (x+2, 649, 266), IRON)
    t((925, 644, 248), (937, 649, 264), ZINC)
    fixed(m, LAB+"clipboard", (996, 636, 200.6), 172, solid=0)
    fixed(m, CITY+"furnitureradiator001a", (661, 557, 179), 0)
    t((655, 637, 160), (1176, 650, 169), PINE)
    for x in (762, 771):
        t((x, 643, 169), (x+4, 648, 299), STEEL)
    for z in (185, 248, 288):
        t((760, 640, z), (777, 650, z+4), IRON)
    t((656, 415, 160), (660, 637, 168), PINE)
    # The last wall by the sink doubles as a pantry.
    t((1154, 175, 226), (1176, 236, 231), PINE)
    t((1154, 172, 259), (1176, 238, 264), PINE)
    for y in (176, 229):
        t((1156, y, 219), (1176, y+4, 259), STEEL)
    for y in (185, 195, 206):
        fixed(m, JUNK+"glassbottle01a", (1163, y, 238), 0, solid=0)
    loose(m, JUNK+"cardboard_box002b", (1146, 544, 174), 2)
    loose(m, JUNK+"cardboard_box004a", (1139, 552, 191), 3)
    loose(m, CITY+"suitcase001a", (1103, 537, 171), 86)
    for x in (833, 937):
        t((x-5, 384, UP), (x+5, 406, 272), PINE)
    t((828, 384, 272), (942, 406, 280), PINE)
    m.finish()

def drying_yard(m):
    t = m.trim
    # Dryers backed against the flues, front handles turned towards
    # the passage. The trolley fits through the 96 HU side opening.
    for x in (-621, -535):
        m.prop(LAUNDRY+"laundry_dryer002", (x, 159, 53), 270)
        t((x-6, 169, 100), (x+6, 181, 144), ZINC)
    m.prop(LAUNDRY+"laundry_washer001a", (-336, 142, 35))
    fixed(m, CITY+"furniturewashingmachine001a", (-204, 175, 22), 270)
    fixed(m, LAUNDRY+"laundry_cart002", (-456, 27, 22), 0)
    m.prop(CITY+"gasmeterpipes001a", (-454, 185, 70), 270)
    loose(m, JUNK+"plasticbucket001a", (-248, 41, 7), 21)
    enamel(m, "laundry", (-132, 115, 126), "east", 83, 18, thickness=6)
    # The pulley line sits just beyond the head of the gallery, with
    # its hem high enough to clear the return route under the stair.
    for y in (-182, -718):
        t((-258, y-4, UP), (-250, y+4, 304), IRON)
        t((-260, y-6, 280), (-248, y+6, 295), ZINC)
        t((-261, y-6, 182), (-247, y+6, 189), STEEL)
    fixed(m,"city27/washline",(-254,-182,288),270,solid=0,name="ls_line",
          DisableBoneFollowers=1,disableshadows=1)
    fixed(m,path("drying_return"),(-254,-182,288),270,solid=0,name="ls_return",
          StartDisabled=1,DisableBoneFollowers=1,disableshadows=1)
    fixed(m, LAUNDRY+"laundry_basket001", (-363, -154, 184))
    loose(m, JUNK+"metalbucket01a", (-403, -153, 168))

    # A closed service door, a lift and the old boiler stack mark
    # the far side. The steel bands tie the annexe to the house.
    for side in (-1, 1):
        x = 255*side+18
        t((x-34, -841, 0), (x+34, -820, 6), GRANITE)
        t((x-36, -841, 6), (x+36, -838, 117), PLASTER)
        t((x-27, -838, 6), (x+27, -834, 112), sides(IRON, north=fitted_panel("metal/metaldoor042a")))
        for a, dz in ((36, 19), (69, -22)):
            m.girder("xz", (x-36, a), (x+36, a+dz), -833, -830, 8, TIMBER)
    enamel(m, "closed", (273, -826, 86), "north", 62, 15, thickness=4)
    for x in (-530, 885):
        t((x-26, -843, 0), (x+26, -816, 632), BRICK, 32)
        for z in range(49, 632, 106):
            t((x-28, -844, z), (x+28, -813, z+4), STEEL)
        t((x-22, -850, 632), (x+22, -821, 729), BRICK)
        t((x-26, -855, 729), (x+26, -816, 737), STONE)
        t((x-20, -850, 737), (x+20, -820, 741), IRON)

    for x in (743, -244):
        m.prop("props_rooftop/antenna03a", (x, -910, 770), 97, solid=0)
    m.prop("props_rooftop/chimneypipe_cluster02a", (-648, -247, 708), 0, solid=0)

    # A little east-facing repair stall under the return, with
    # a worklight and a gas meter. Under the kitchen the boiler is vented
    # above head height instead of into the tenement.
    m.prop(CITY+"gasmeterpipes002a", (1013, -34, 74), 270)
    for x in (975, 990):
        t((x-2, -42, 8), (x+2, -38, 318), STEEL)
    m.prop(CITY+"gaspipes001a", (984, -45, 41), 270)
    fixed(m, CITY+"bench01a", (141, -510, 20), 0)
    fixed(m, JUNK+"trashbin01a", (143, -573, 20), -11)
    loose(m, JUNK+"garbage_newspaper001a", (146, -534, 33), -11)
    m.prop("props_forest/table_shed", (-581, -336, 0))
    m.prop(CITY+"gasmeterpipes001a", (-608, -335, 89))
    loose(m, CITY+"tools_wrench01a", (-572, -343, 36), 113)
    loose(m, CITY+"tools_pliers01a", (-576, -315, 36), 33)
    fixed(m, JUNK+"gascan001a", (-580, -417, 16), 4)
    m.prop(CITY+"light_cagelight02_on", (-616, -285, 111), 0, solid=0)
    m.lamp((-595, -274, 102), WARM, 51, 176)
    for x in (575, 625):
        loose(m, CITY+"oildrum001", (x, -818, 1))
    loose(m, JUNK+"wood_pallet001a", (501, -794, 6), 5)
    m.finish()

def wear(m):
    # The boiler wash, public notices, doorstep mats and the runner
    # under Malin's feet have different causes. Keep the workbench and
    # the silhouette of the stair free of competing detail.
    for pt, tex in (((1, 565, 1), "decalrug005a"), ((748, 564, 1), "decalrug005a"),
                    ((111, 649, 74), "decal_posters001a"), ((434, 562, 84), "decal_posters003a"),
                    ((-549, 649, 118), "decal_signfire002a"), ((-94, 649, 236), "decal_posters005a"),
                    ((-287, -25, 67), "decalgraffiti005a"), ((-618, -626, 59), "decalgraffiti007a"),
                    ((-182, -25, 216), "decal_posters002a"), ((378, -25, 53), "decalconcretedrain002a"),
                    ((172, -843, 220), "decal_posters001a"), ((798, 236, 161), "decalrug001a"),
                    ((869, 522, 161), "decalrug003a"), ((977, 386, 238), "decal_posters001a")):
        m.entity("infodecal", pt, texture="decals/"+tex)

    # The stair light switch and the small electrical cupboard share
    # the same conduit.
    t = m.trim
    t((-140, 186, 51), (-128, 201, 73), IRON)
    t((-137, 192, 73), (-133, 195, 141), STEEL)
    t((-129, 188, 58), (-126, 198, 67), ZINC)
    for z in (136, 141):
        t((-138, 5, z-2), (401, 9, z), IRON)
    t((659, 646, UP), (1175, 650, UP+8), PINE)
    m.finish()

def signals(m):
    # The first tap is physical. The address on the back of the cart
    # book gives the caller the rhythm for the second tap.
    for i in (1, 2):
        m.entity("ambient_generic", (854, -37, 219), targetname=f"ls_knock{i}",
                 message=f"physics/wood/wood_box_impact_soft{i}.wav", health=10, pitch=86,
                 pitchstart=86, radius=745, spawnflags=16 | 32)
    m.entity("ambient_generic", (-356, 137, 192), targetname="ls_water",
             message="ambient/water/drip_loop1.wav", health=6, pitch=101, pitchstart=101,
             radius=285, spawnflags=16)
    # The residents collect the first water. The baskets appear under
    # the sinks only once the block is back on the main.
    for x in (-428, -521):
        fixed(m, JUNK+"plasticbucket001a", (x, 141, 166.23), 27, name="ls_buckets",
              StartDisabled=1, solid=0)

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
    opal = (234, 230, 215)
    for x, y, h, c, power, radius in (
            (-33, 482, 144, opal, 143, 327), (-30, 158, 144, WARM, 114, 277),
            (-418, 109, 144, PUBLIC, 95, 300), (312, 463, 144, WARM, 148, 287),
            (283, 108, 144, NEUTRAL, 107, 250), (550, 434, 144, WARM, 83, 267),
            (938, 416, 144, NEUTRAL, 75, 236), (728, 128, 144, NEUTRAL, 112, 283),
            (-517, 405, 300, opal, 141, 346), (-412, 98, 300, opal, 85, 267),
            (-91, 457, 300, WARM, 76, 287), (48, 138, 300, opal, 86, 238),
            (411, 392, 300, NEUTRAL, 204, 396), (345, 125, 300, WARM, 128, 355),
            (882, 229, 300, WARM, 165, 392), (912, 529, 300, PUBLIC, 194, 363)):
        m.prop(CITY+"lamp_bell_on", (x, y, h-16.57), 0, solid=0)
        m.lamp((x, y, h-39), c, power, radius)
    for y, c, power in ((273, PUBLIC, 94), (515, NEUTRAL, 69)):
        m.prop(HOUSE+"lights_florescent01a", (1090, y, 140.625), solid=0)
        m.lamp((1090, y, 121), c, power, 282)
    for x, y, yaw in ((-155, -26, 270), (657, -26, 270), (753, -843, 90),
                      (-221, -843, 90), (1135, -318, 180)):
        m.prop(CITY+"light_cagelight02_on", (x, y, 116), yaw, solid=0)
        v = (0, -21) if yaw == 270 else (0, 21) if yaw == 90 else (-21, 0)
        m.lamp((x+v[0], y+v[1], 104), WARM, 52, 242)

def routes(m):
    for x, y in ((0, 537), (0, 378), (88, 307), (219, 307), (0, 245), (0, 101), (0, -111),
                 (-230, 480), (-209, 309), (-212, 104), (-337, 68), (-488, 75), (-578, 77),
                 (218, 135), (339, 135), (532, 126), (751, 121), (915, 123),
                 (747, 332), (765, 539), (913, 336), (908, 542),
                 (1085, 125), (1088, 319), (1086, 513), (274, 307), (333, 455),
                 (-504, -107), (-306, -107), (259, -107), (517, -107), (743, -99), (1007, -96),
                 (-337, -281), (-64, -281), (190, -297), (468, -302), (730, -275), (886, -244),
                 (1062, -299), (1064, -532), (1065, -788), (875, -785), (688, -785),
                 (469, -762), (244, -772), (-43, -771), (-265, -760), (-554, -774),
                 (-549, -498), (-536, -218), (-301, -527), (191, -527), (472, -531),
                 (717, -531)):
        m.node(x, y, 6)
    for x, y in ((-185, 301), (-28, 452), (92, 400), (59, 278), (-21, 108), (-169, 103),
                 (-390, 108), (-509, 111), (-521, 68), (-580, 52), (-581, 148), (236, 105), (465, 111),
                 (-3, -103), (-257, -89), (-542, -102), (-545, -339), (-543, -535),
                 (-532, -776), (-303, -776), (-80, -776), (150, -776), (388, -776),
                 (613, -776), (894, -681), (1074, -771), (1060, -552), (1066, -317),
                 (1056, -96), (789, -99), (580, -99), (328, -97), (180, -105)):
        m.node(x, y, UP+6)
    for x, y, h in ((-270, 482, 8), (-364, 482, 50), (-536, 485, 80),
                    (-536, 302, 80), (-395, 303, 105), (-306, 303, 144),
                    (905, -341, 18), (905, -433, 72), (905, -532, 120),
                    (905, -609, 160)):
        m.node(x, y, h+6)
    # There was a single shared link through the 108 HU opening. When
    # both shifts met, a temporary obstruction sent one of them down to
    # the yard and back up the opposite flight. Allow a clear line either
    # side of the fanlight centre, well inside the two jamb clips.
    for x in (-38, 14):
        for y in (-62, 44):
            m.node(x, y, UP+6)
    # Keep a straight link either side of the door. Door state is
    # checked at run time. Angled traces cut the jamb and can leave
    # the whole room disconnected.
    for x, y in ((240, 399), (419, 393), (552, 365), (789, 75),
                 (872, 262), (883, 480), (1055, 516)):
        m.node(x, y, UP+6)


def landing_c():
    m = District("sky_day01_04")
    north_wing(m)
    street_view(m)
    court(m)
    flights(m)
    joinery(m)
    returns(m)
    commons(m)
    lodge(m)
    canteen(m)
    upstairs(m)
    flat(m)
    drying_yard(m)
    wear(m)
    signals(m)
    lighting(m)
    routes(m)
    return m
