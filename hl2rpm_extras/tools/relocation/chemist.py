"""Terez, west of the tram stop. The chemist and its courtyard flats."""
from __future__ import annotations

from architecture import (District, Surface, fit, fitted_panel, sides, out, wall, ND, SKY, TRIGGER,
                          SILL, window_cuts)
from civic import enamel, rail, stairs
from doorways import portal
from facades import Elevation
from foundry import path as casting
from railway import (ASHLAR, BASE, BRICK, CEILING, CONC, CORNICE, GRANITE, IRON,
                     LIME, NAVY, NEUTRAL, PUBLIC, RUBBLE, SLABS,
                     STEEL, STONE, TIMBER, TRIM, WARM, WHITE, ZINC)

CITY = "props_c17/"
HOUSE = "props_interiors/"
LAB = "props_lab/"
JUNK = "props_junk/"
COURT = "building_template/courtyard_template"
WASH = "plaster/plasterwall017a"
YELLOW = "plaster/plasterwall005a"
PINK = "plaster/plasterwall009b"
CHALK = "plaster/plasterwall014a"
WET = "tile/tilewall006a"
GREEN = "tile/tilefloor008a"
LINEN = "tile/tilefloor018a"
PINE = "wood/woodwall002a"
OAK = "wood/woodfloor007a"
PANE = Surface("glass/glasswindow007a", .19, .19)
MARK = "props/sign_pharmacy01a"
GLASS = "storefront_template/storefront_template001a"
SHADE = "metal/metalshutters001a"


def glass_drawer(face):
    """Return slot in the last shutter bay, below the old after-hours window."""
    m, b = face.m, face.band
    # The public door is 110 units to the left. Keep its approach and
    # sight line free even when the player is using the drawer.
    b(721, 793, 16, 40, 0, 6, ASHLAR)
    b(724, 790, 16, 37, 6, 31, NAVY)
    b(719, 795, 12, 43, 31, 35, STONE)
    # Solid mounting board. Let the casing wrap around it instead of
    # drawing a second backing plate through the front of the hatch.
    b(724, 790, 6, 22, 35, 74, OAK, 8)
    m.entity("info_lighting", face.p(757, 53, 59), targetname="rx_case_light")
    m.prop(casting("return_hatch"), face.p(757, 0, 0), solid=0, lightingorigin="rx_case_light")
    face.sign("return_glass", 757, 39, 65, 48, 12, 2)

    def slab(lo, hi, material):
        a, c = face.p(*lo), face.p(*hi)
        return m.brush(tuple(map(min, a, c)), tuple(map(max, a, c)), material, 8)

    # The original 8 HU of travel and the use target remain on the
    # brush. Fit the visible pull to its front. It slides in with the
    # drawer and never becomes a second use target.
    m.entity("func_button", face.p(757, 37, 45), targetname="rx_slot", spawnflags=3072,
             movedir="0 270 0", speed=38, wait=.43, lip=7, sounds=3,
             children=[slab((732, 30, 36), (782, 40, 54), ND),
                       slab((739, 40, 42), (775, 45, 48), ND)])
    m.prop(casting("vial_press"), face.p(757, 40, 45), solid=0,
           kind="dynamic_override", parentname="rx_slot", DisableBoneFollowers=1)
    # When Barta is seeing patients quietly he still leaves CLOSED on the
    # main shutter. The price enamel on the cabinet is the private signal.
    m.entity("func_brush", face.p(757, 39, 19), targetname="rx_deposit",
             StartDisabled=1, solidity=1,
             children=[slab((733, 37, 13), (781, 40, 25),
                            sides(NAVY, north=fit("city27/rail/refund", 512, 128)))])
    m.entity("ambient_generic", face.p(757, 47, 41), targetname="rx_glass_sound",
             message="physics/glass/glass_bottle_impact_hard1.wav",
             health=5, pitch=93, radius=245, spawnflags=48)
    m.node(*face.p(757, 92, 6))


def receiving_case(face):
    # Set into the blind wall across from the old tram car.
    # It can be read straight on from the stop before choosing a door.
    b = face.band
    b(22, 123, 0, 5, 43, 99, TRIM)
    b(21, 124, 0, 12, 98, 101, ZINC)
    b(23, 122, 0, 9, 41, 44, IRON)
    for u in (23, 116):
        b(u, u+6, 0, 8, 44, 98, STEEL)
    face.sign("rx_yard", 72, 8, 71, 86, 43, 3)
    # The board is in the shadow of the recessed bay. Carry the same
    # enamel lamp as the ROOMS door over the lip of the notice case.
    b(65, 79, 0, 4, 113, 132, STEEL)
    b(68, 76, 4, 45, 123, 127, IRON)
    face.m.prop(CITY+"light_domelight02_on", face.p(72, 37, 123), solid=0)
    face.m.lamp(face.p(72, 42, 103), WARM, 18, 122)
    face.m.finish()


def street(face):
    """A shared plinth with two approaches to different halves of the same building."""
    m, b = face.m, face.band
    # The municipal flats entrance retains its stonework and a deep reveal.
    # The narrow doors have different centres despite the regular upper bays.
    for u, v in ((145, 184), (252, 284)):
        b(u, v, 0, 15, 0, 112, ASHLAR)
        b(u-2, v, 15, 18, 0, 26, RUBBLE)
    b(145, 284, 0, 21, 111, 119, LIME)
    b(143, 286, 0, 26, 119, 123, IRON)
    b(145, 284, 0, 8, 123, 145, STONE)
    face.sign("rx_rooms", 218, 10, 134, 72, 16, 2)
    m.prop("props_c17/light_domelight02_on", face.p(218, 16, 111), solid=0)
    m.lamp(face.p(218, 36, 96), WARM, 17, 145)
    portal(m, "square", "arch", "north", narrow=True, distance=93)

    # A painted shopfront fills the remaining bays. Recess each shutter
    # behind the cast posts and keep the transom above it in the shade.
    b(284, 842, 0, 12, 112, 144, NAVY)
    b(282, 843, 0, 23, 141, 145, STEEL)
    b(283, 843, 0, 22, 109, 113, IRON)
    face.sign("chemist", 454, 14, 127, 232, 27, 2)
    # Two small bulkhead lights throw a grazing pool over the lettering.
    for u in (367, 542):
        b(u-4, u+4, 17, 49, 141, 145, IRON)
        m.prop("props_c17/light_domelight02_on", face.p(u, 42, 141), solid=0)
        m.lamp(face.p(u, 46, 124), NEUTRAL, 15, 124)
    for u, v in ((296, 396), (406, 503), (514, 608), (695, 831)):
        b(u, v, 0, 13, 0, 24, RUBBLE)
        b(u, v, 0, 18, 24, 29, STONE)
        b(u, v, 0, 6, 29, 93, face.front(fit(SHADE, 256, 256)))
        b(u, v, 6, 10, 30, 34, IRON)
        b(u, v, 0, 14, 92, 96, NAVY)
        b(u, v, 0, 7, 96, 109, face.front(Surface(GLASS, .14, .16)))
        mid = round((u+v)/2)
        b(mid-2, mid+2, 7, 13, 96, 109, STEEL)
    for u, v in ((284, 296), (396, 406), (503, 514), (608, 618), (686, 695), (831, 842)):
        b(u, v, 0, 16, 0, 110, NAVY)
        b(u, v, 16, 19, 0, 26, IRON)
        b(u, v, 16, 20, 100, 109, STEEL)
    face.sign("closed", 560, 9, 61, 47, 13)
    glass_drawer(face)
    # The old projecting pharmacy sign is readable along both rails.
    # Its crossbar and chains are attached to the mullion beside the flats.
    b(287, 293, 12, 72, 135, 139, IRON)
    for v in (35, 65):
        b(289, 291, v-1, v+1, 123, 135, STEEL)
    b(286, 294, 26, 74, 77, 125, IRON)
    for u, direction in ((286, "east"), (294, "west")):
        x, y, z = face.p(u, 50, 101)
        a, c = sorted((x, x+(1 if direction == "east" else -1)))
        m.trim((a, y-22, z-22), (c, y+22, z+22),
               sides(IRON, **{direction: fit(MARK, 128, 128)}), 8)
    portal(m, "square", "dispense", "north", narrow=True, locked=True, distance=94)
    for u in (218, 652):
        m.node(*face.p(u, 90, 6))
    m.finish()


# The street runs east to west. The gate leads to a courtyard at -4,
# bypassing both the locked sales floor and the dispensing room.
COUNTER = ((-383, -256, 42, 113),)
CASEMENT = ((-167, -76, 43, 119), (-18, 86, 43, 119), (307, 396, 60, 126))
FLATS = ((-386, -297, 199, 278), (-238, -150, 199, 278), (-99, -11, 199, 278),
         (44, 126, 199, 278), (180, 250, 199, 278), (315, 396, 199, 278))


def fabric(m):
    b = m.structural
    # Street block and party walls. Different floor finishes follow the
    # room boundaries, including the square return under the upper flight.
    for x, i, mat in ((-432, -232, LINEN), (-232, 134, GREEN), (134, 432, GRANITE)):
        b((x, -8, -32), (i, 368, 0), sides(CONC, top=mat))
    b((-432, -8, 0), (-416, 368, 320), CHALK)
    b((416, -8, 0), (432, 368, 320), WASH)
    b((-416, 352, 0), (124, 368, 144), sides(CONC, south=WET))
    b((124, 352, 0), (416, 368, 144), WASH)
    b((-416, 352, 144), (416, 368, 304), sides(CONC, south=YELLOW))
    b((-432, -8, 304), (432, 368, 320), sides(CONC, bottom=CEILING))
    b((-416, -8, 144), (282, 352, 160), sides(CONC, top=OAK, bottom=CEILING))
    b((282, -8, 144), (416, 100, 160), sides(CONC, top=GRANITE, bottom=CEILING))
    back = sides(CHALK, north=WASH)
    wall(m, "x", (-8, 8), -416, 416, 0, 144, back,
         window_cuts(CASEMENT, (-368, -280, 0, 128), (154, 268, 0, 127)))
    wall(m, "x", (-8, 8), -416, 416, 160, 304, back, window_cuts(FLATS))
    wall(m, "y", (124, 144), 8, 352, 0, 144, sides(WASH, west=WET), [(196, 284, 0, 110)])
    wall(m, "y", (270, 282), 8, 352, 0, 144, WASH, [(18, 111, 0, 119)])
    wall(m, "y", (270, 282), 8, 352, 160, 304, WASH, [(18, 97, 160, 269)])
    # Back of the counter. The only opening facing customers is glazed.
    wall(m, "x", (132, 148), -416, -224, 0, 144, WET, window_cuts(COUNTER))
    wall(m, "y", (-240, -224), 8, 132, 0, 144, WET, [(31, 109, 0, 106)])

    # A short common gallery, one occupied flat and a condemned room.
    wall(m, "y", (24, 40), 8, 352, 160, 304, CHALK,
         [(29, 130, 160, 269)])
    wall(m, "y", (-143, -127), 8, 352, 160, 304, sides(YELLOW, east=WET),
         [(34, 152, 160, 266)])
    wall(m, "x", (193, 209), -416, -143, 160, 304, sides(YELLOW, north=PINK),
         [(-270, -190, 160, 266)])
    wall(m, "x", (188, 204), 40, 270, 160, 304, WASH)
    b((40, 204, 160), (270, 352, 304), WASH)
    b((-127, 220, 160), (24, 352, 304), WET)
    # The side entrance and the shop return to different doorsteps.
    for name in ("arch", "dispense"):
        portal(m, "chemist", name, "south", narrow=True, distance=93)
    m.entity("info_player_start", (217, 251, 5), angles="0 270 0")


def windows(m, openings, y):
    panes = []
    for a, b, z, h in openings:
        panes.append(m.brush((a, y-1, z), (b, y+1, h), sides(ND, south=PANE, north=PANE)))
        m.trim((a-5, y-14, z-SILL), (b+5, y+11, z), LIME)
        for x in (a+1, (a+b)//2, b-1):
            m.trim((x-2, y-4, z), (x+2, y+4, h), PINE)
        for v in (z+2, h-20, h-2):
            m.trim((a, y-5, v-2), (b, y+5, v+2), PINE)
    m.entity("func_brush", children=panes, solidity=2, spawnflags=2)
    m.finish()


def arcade(m):
    t = m.trim
    windows(m, CASEMENT+FLATS, 0)
    windows(m, COUNTER, 140)
    # Spring the three ribs above the line of a citizen's head. The
    # tapered imposts, lamp and passage all point to the same exit.
    for y in (-8, 126, 304):
        for a, b in ((144, 155), (267, 270)):
            t((a, y-1, 0), (b, y+17, 95), ASHLAR)
            t((a-2, y-2, 0), (b+2, y+18, 21), RUBBLE)
            t((a-2, y-3, 89), (b+2, y+19, 96), CORNICE)
        # Short segments leave actual sunlight between the ribs.
        arc = ((151, 94), (163, 108), (183, 119), (211, 123),
               (239, 119), (259, 108), (271, 94))
        for (a, z), (b, h) in zip(arc, arc[1:]):
            m.detail.append(m.prism("xz", [(a, z), (b, h), (b, 129), (a, 129)],
                                    y-1, y+17, LIME))
        if y > 0:
            t((144, y, 129), (270, y+16, 144), WASH)
        t((202, y-3, 117), (220, y+19, 130), ASHLAR)
    for x, u in ((146, 149), (265, 268)):
        t((x, 13, 0), (u, 123, 8), BASE)
    t((265, 144, 0), (270, 302, 8), BASE)
    t((141, 297, 0), (146, 347, 8), BASE)
    m.finish()

    # The root of the stair is visible from the arch. Solid underneath
    # the half landing to keep both hulls clear of a head-height trap.
    m.structural((282, 230, 0), (416, 352, 80), sides(WASH, top=GRANITE))
    stairs(m, "y", 100, 230, 284, 344, 0, 80, 10, handrail=344, square_ends=True)
    stairs(m, "y", 230, 100, 354, 414, 80, 160, 10, handrail=354, square_ends=True)
    m.detail.append(m.prism("yz", [(100, 0), (230, 0), (230, 80)], 344, 348, STEEL))
    t((352, 101, 0), (416, 230, 74), WASH)
    rail(m, "x", 283, 350, 97, 160, posts=3)
    t((282, 94, 143), (416, 102, 157), TRIM)
    m.finish()


def yard(m):
    b, t = m.structural, m.trim
    # Open sky between three party walls. A low washhouse steps down
    # away from the east flank of the street block. The brick flue and
    # glazed clerestory are the first objects on axis through the gate.
    b((-432, -608, -32), (432, -8, -4), sides(top=SLABS))
    b((-432, -608, -4), (-416, -8, 422), BRICK, 32)
    b((416, -608, -4), (432, -8, 482), WASH, 32)
    b((-416, -608, -4), (416, -558, 492), BRICK, 32)
    b((-432, -8, 320), (432, 48, 480), CHALK, 32)
    for x, i, h in ((-432, -424, 422), (424, 432, 482)):
        b((x, -608, h), (i, -8, 808), SKY, 64)
        b((x, -8, 480), (i, 48, 808), SKY, 64)
    b((-424, -608, 492), (424, -600, 808), SKY, 64)
    # Infill behind the two attic corners above the differing eaves.
    b((-424, -608, 422), (-416, -600, 492), SKY, 64)
    b((416, -608, 482), (424, -600, 492), SKY, 64)
    b((-424, 40, 480), (424, 48, 808), SKY, 64)
    b((-432, -608, 808), (432, 48, 824), SKY, 64)
    # The east wall has one stair bay between paired apartment windows.
    for at, facing, n, widths, levels in (
            ((416, -8, 0), "west", 550, [141, 126, 141, 142], (0, 160, 320)),
            ((-416, -8, 0), "south", 832, [110, 128, 145, 145, 146, 158], (320,)),
            ((416, -558, 0), "north", 832, [161, 165, 161, 181, 164], (160, 320))):
        e = Elevation(m, at, facing)
        for level in levels:
            pos = 0
            for j, width in enumerate(widths):
                pattern = "002c" if facing == "south" else "001c"
                if facing == "west" and j == 1:
                    pattern = "002e"
                if facing == "north" and j in (0, 4):
                    pattern = "001d"
                e.band(pos, pos+width, 0, 2, level, level+160, e.front(fit(COURT+pattern), CHALK), 32)
                pos += width
            assert pos == n
            e.band(0, n, 2, 7, level, level+6, STONE, 32)
        e.band(0, n, 0, 13, 469, 480, CORNICE, 32)
        e.band(0, n, 0, 16, 480, 486, ZINC, 32)
        if facing == "south":
            e.pipes(118, 471)
            e.stack(268, -24, 471, 46, 28, 81)
        elif facing == "north":
            e.pipes(501, 472)
            e.balcony(563, 346, 138)
            e.stack(137, -21, 476)
        else:
            e.pipes(403, 472)
            e.balcony(82, 189, 113)
        m.finish()
    # Cast-stone sill course, patch from a former adjoining building
    # and chimney breast carried down to the foot of the yard.
    t((-416, -558, 406), (-400, -8, 427), CORNICE)
    # Old plaster survives between the flashing marks. Recessed
    # pockets in the mortar show where the joists were cut flush.
    m.detail.append(m.prism("yz", [(-545, -4), (-111, -4), (-111, 158),
                                   (-323, 258), (-545, 158)], -416, -412, BASE))
    for y in (-544, -119):
        t((-416, y, -4), (-409, y+8, 158), RUBBLE)
    t((-412, -535, 142), (-410, -115, 151), STONE)
    for y in range(-507, -117, 37):
        t((-411, y, 141), (-408, y+6, 153), IRON)
    # The surviving flue projects beyond the brick coping.
    t((-416, -98, -4), (-398, -57, 305), BRICK)
    t((-416, -95, 305), (-401, -60, 452), BRICK)
    for z in (298, 442):
        t((-420, -100, z), (-394, -55, z+8), STONE)
    t((-418, -98, 450), (-396, -57, 454), ZINC)
    for start, end in (((-545, 158), (-323, 258)), ((-323, 258), (-111, 158))):
        m.girder("yz", start, end, -419, -409, 10, LIME)
    t((-416, -558, -4), (-399, -535, 403), RUBBLE)
    t((-416, -16, 147), (416, -8, 155), CORNICE)
    t((-416, -19, 308), (416, -8, 315), STONE)
    for x, i in ((-416, -368), (-280, 154), (268, 416)):
        t((x, -14, -4), (i, -8, 28), RUBBLE)
        t((x, -16, 28), (i, -8, 33), STONE)
    # A shallow stone threshold avoids a ledge under the outward
    # opening at the back of the pharmacy.
    for x, i in ((-368, -280), (154, 268)):
        t((x, -25, -4), (i, -8, 0), GRANITE)
    m.finish()
    # Single-storey boiler house. A narrow service pen extends to the
    # west under a separate mono-pitch roof with an exposed heel.
    b((46, -558, -4), (416, -335, 149), BRICK)
    t((44, -335, -4), (416, -327, 32), RUBBLE)
    t((42, -335, 32), (416, -324, 38), STONE)
    t((38, -558, 146), (416, -307, 153), ZINC)
    for x in (124, 276, 369):
        width = 101 if x == 124 else 70
        a = x-width//2
        t((a, -335, 52), (a+width, -332, 125),
          sides(IRON, north=fit(GLASS)))
        for u in (a, a+width//2, a+width):
            t((u-2, -332, 52), (u+2, -326, 125), STEEL)
        for z in (50, 102, 124):
            t((a-2, -332, z), (a+width+2, -326, z+4), IRON)
        t((a-5, -335, 46), (a+width+5, -320, 51), ZINC)
    t((188, -335, -4), (234, -298, 186), BRICK)
    for low, high, a, c in ((186, 325, 192, 230), (325, 539, 195, 227)):
        t((a, -353, low), (c, -306, high), BRICK)
        t((a-3, -356, high-9), (c+3, -303, high), STONE)
    t((189, -358, 539), (233, -301, 543), ZINC)
    # Existing loading rail, hooks and the bolted shoe of its canopy.
    m.detail.append(m.prism("yz", [(-558, 159), (-330, 128), (-330, 136),
                                    (-558, 167)], -397, 47, ZINC))
    for x in (-379, -122, 28):
        t((x-4, -356, -4), (x+4, -348, 127), STEEL)
        t((x-7, -360, -4), (x+7, -344, 18), IRON)
        m.girder("yz", (-555, 154), (-332, 123), x-4, x+4, 8, IRON)
        m.girder("yz", (-404, 131), (-352, 83), x-4, x+4, 7, STEEL)
    t((-393, -358, 113), (45, -345, 122), TRIM)
    t((-392, -342, 124), (49, -326, 130), STEEL)
    m.finish()
    # Roof runoff goes through the gully rather than the shop door.
    t((-395, -296, -4), (334, -279, -3), sides(IRON, top="metal/metalgrate013a"))
    t((-66, -323, -4), (-42, -300, -2), IRON)
    for z in (118, 127):
        t((-409, -558, z), (42, -552, z+5), STEEL)
    # Looking out of the arch, the lamp on the flue is on axis. Its pool
    # catches the gully and the first casement, but leaves the warmer
    # workbench and the far socket as the two bright points of the route.
    # Run the lighting conduit into the existing service canopy.
    t((44, -336, 134), (200, -331, 138), IRON)
    for x in (54, 116, 176):
        t((x, -335, 132), (x+5, -329, 140), STEEL)
    t((185, -335, 134), (189, -294, 138), IRON)
    t((185, -298, 134), (213, -294, 138), IRON)
    t((209, -298, 119), (213, -294, 136), IRON)
    t((203, -298, 111), (219, -294, 129), STEEL)
    m.prop(CITY+"light_cagelight02_on", (211, -293, 120), 90, solid=0)
    m.lamp((211, -268, 114), PUBLIC, 39, 223)
    m.prop(CITY+"light_cagelight02_on", (-126, -557, 97), 90, solid=0)
    m.lamp((-126, -532, 91), WARM, 91, 259)
    m.prop(CITY+"light_cagelight02_on", (-254, -9, 119), 270, solid=0)
    m.lamp((-254, -31, 107), WARM, 33, 211)
    m.finish()


def fixed(m, mdl, at, yaw=0, *, solid=6, **kwargs):
    m.prop(mdl, at, yaw, kind="dynamic_override", solid=solid, **kwargs)


def loose(m, mdl, at, yaw=0, **kwargs):
    m.prop(mdl, at, yaw, kind="physics", spawnflags=1, **kwargs)


def counter(m):
    t = m.trim
    # Beeched counter with two open compartments for parcels. Keep a
    # staff lane in front of the small window to the dispensary.
    t((-416, 206, 0), (-135, 225, 6), PINE)
    t((-416, 220, 6), (-135, 227, 40), NAVY)
    t((-416, 197, 40), (-131, 231, 44), TIMBER, 8)
    t((-416, 224, 7), (-135, 229, 11), PINE)
    for x in (-411, -346, -277, -202, -141):
        t((x-3, 204, 6), (x+3, 229, 40), PINE)
    for x in (-378, -311, -240, -171):
        t((x-25, 227, 13), (x+25, 228, 34), STEEL)
    t((-416, 204, 21), (-141, 220, 24), OAK)
    fixed(m, CITY+"cashregister01a", (-180, 214, 57), 179)
    fixed(m, LAB+"clipboard", (-216, 211, 44.6), 198, solid=0)
    fixed(m, LAB+"desklamp01", (-389, 213, 55), 21, solid=0)
    m.lamp((-371, 207, 73), WARM, 48, 152)
    # The old queue rail is gone. The till screen still has two feet
    # in the oak and a slot for passing a small change tray.
    for x in (-393, -272):
        t((x-2, 217, 44), (x+2, 222, 112), STEEL)
        t((x-5, 215, 44), (x+5, 224, 50), IRON)
    for z in (58, 96, 110):
        t((-393, 218, z), (-272, 221, z+3), IRON)
    m.entity("func_brush", solidity=2, spawnflags=2, children=[
        m.brush((-391, 219, 61), (-274, 220, 96), sides(ND, north=PANE, south=PANE))])
    enamel(m, "closed", (-330, 223, 81), "north", 48, 13, thickness=3)
    m.finish()

    # Dispensing shelves flank the inside door. The prescription bench
    # has been emptied in haste except for three brown bottles.
    fixed(m, CITY+"shelfunit01a", (109, 94, 0), 90)
    fixed(m, CITY+"shelfunit01a", (-49, 339, 0), 180)
    t((-412, 12, 0), (-380, 132, 39), PINE)
    t((-416, 9, 39), (-376, 132, 43), LIME)
    for y in (31, 69, 108):
        for h in (11, 27):
            t((-380, y-16, h-6), (-378, y+16, h+6), TIMBER)
            t((-378, y-5, h), (-376, y+5, h+2), IRON)
    for y in (44, 50, 69):
        loose(m, JUNK+"glassbottle01a", (-389, y, 50.4), 18)
    fixed(m, LAB+"clipboard", (-392, 94, 43.6), -11, solid=0)
    for z in (72, 95, 122):
        t((-416, 10, z), (-401, 129, z+3), TIMBER)
    for y in (14, 126):
        t((-416, y, 43), (-402, y+3, 123), PINE)
    for y in (24, 31, 37, 45, 68, 95, 101, 107):
        fixed(m, JUNK+"glassbottle01a", (-407, y, 82), 20, solid=0)
    # Hold the shutters inside the reveals, short of the shaft door.
    for x, i in ((-416, -265), (-172, -81), (-10, 113)):
        t((x, 344, 21), (i, 352, 112), NAVY)
        t((x+5, 342, 26), (i-5, 344, 107), sides(IRON, south=fit(SHADE, 256, 256)))
        t((x-1, 338, 21), (i, 346, 26), PINE)
    fixed(m, CITY+"bench01a", (-367, 324, 20), 270)
    loose(m, JUNK+"garbage_newspaper001a", (-371, 316, 23), -14)
    fixed(m, CITY+"furnitureradiator001a", (-80, 17, 19), 90)
    loose(m, JUNK+"cardboard_box002b", (74, 321, 14), 6)
    loose(m, JUNK+"cardboard_box001a", (-13, 308, 12), -19)
    # Dropped parcel and a broken sight line between the door and the
    # back room. There is space to dodge on both sides of the island.
    t((-58, 107, 0), (32, 143, 5), PINE)
    t((-57, 108, 5), (31, 142, 32), NAVY)
    t((-60, 104, 32), (34, 146, 36), LIME)
    fixed(m, LAB+"clipboard", (-35, 129, 36.6), 42, solid=0)
    loose(m, JUNK+"cardboard_box001a", (6, 124, 48), 5)
    m.finish()


def rooms(m):
    # The couple's two rooms. Living and mending share a table.
    # A lodger has taken the inside bedroom with no courtyard light.
    t = m.trim
    for x in (24, 40, -143, -127):
        a, b, h = (29, 130, 269) if x > 0 else (34, 152, 266)
        for y in (a, b):
            t((x-3, y-4, 160), (x+3, y+4, h), OAK)
        t((x-3, a-4, h-2), (x+3, b+4, h+7), OAK)
    for x in (-270, -190):
        t((x-4, 189, 160), (x+4, 213, 266), OAK)
    t((-274, 189, 264), (-186, 213, 271), OAK)
    t((98, 183, 160), (169, 188, 273), PINE)
    t((106, 182, 160), (161, 183, 266), sides(IRON, south=fitted_panel("metal/metaldoor042a")))
    for x in (102, 166):
        t((x-4, 179, 160), (x+4, 183, 275), TIMBER)
    fixed(m, CITY+"suitcase001a", (203, 168, 169), -12)
    fixed(m, CITY+"furnitureradiator001a", (201, 21, 179), 90)
    fixed(m, HOUSE+"furniture_couch01a", (-389, 109, 182))
    fixed(m, CITY+"furnituretable002a", (-282, 57, 178), 0)
    loose(m, HOUSE+"furniture_chair03a", (-322, 60, 181), 7)
    loose(m, JUNK+"garbage_coffeemug001a", (-279, 44, 200), 5)
    loose(m, JUNK+"garbage_newspaper001a", (-279, 66, 200), 29)
    fixed(m, CITY+"furnitureshelf001a", (-178, 22, 204), 90)
    fixed(m, HOUSE+"furniture_lamp01a", (-388, 34, 194))
    m.lamp((-377, 40, 222), WARM, 44, 192)
    fixed(m, CITY+"furniturefridge001a", (-2, 192, 197), 180)
    fixed(m, CITY+"furniturestove001a", (-52, 193, 180), 270)
    fixed(m, CITY+"furnituresink001a", (-100, 194, 183), 270)
    loose(m, HOUSE+"pot01a", (-56, 187, 206), 31)
    fixed(m, CITY+"furniturebed001a", (-361, 304, 178))
    fixed(m, CITY+"furnituremattress001a", (-361, 304, 174), 0, solid=0)
    fixed(m, HOUSE+"furniture_cabinetdrawer02a", (-158, 297, 199), 180)
    fixed(m, CITY+"frame002a", (-317, 350, 229), 270, solid=0, skin=2)
    for a, b, y in ((-416, -270, 189), (-190, -143, 189), (-416, -143, 348),
                    (-127, 24, 216), (40, 98, 184), (169, 270, 184)):
        t((a, y, 160), (b, y+4, 169), PINE)
    m.finish()


def shutters(m):
    """Separate the three moving barriers. The yard exit only opens the
    dispensary. The two inside grilles expose the shop floor to the street
    and to the pharmacist only after the player has made that safe.
    """
    t = m.trim
    brass = "metal/metalwall004a"
    for low, high, direction in ((-368, -324, 180), (-324, -280, 0)):
        parts = [m.brush((low, -3, 0), (high, 3, 108), sides(IRON, north=fit(SHADE, 256, 256),
                          south=fit(SHADE, 256, 256)), 8)]
        for edge in (low+1, high-2):
            parts.append(m.brush((edge-1, -5, 0), (edge+1, 5, 107), NAVY))
        for z in (2, 89):
            parts.append(m.brush((low, -5, z), (high, 5, z+5), STEEL))
        m.entity("func_door", ((low+high)//2, 0, 54), targetname="rx_back", children=parts,
                 movedir=f"0 {direction} 0", lip=-3, speed=48, wait=-1, dmg=0,
                 spawnflags=0, **(dict(noise1="Doors.Move6", noise2="Doors.FullOpen6") if direction else {}))
    t((-397, -26, 108), (-251, 11, 128), STEEL)
    for x in (-371, -277):
        t((x-4, -12, 0), (x+4, -8, 108), IRON)
    enamel(m, "loading", (-324, -28, 118), "south", 67, 15)
    for name, x, a, b, h, angle in (("rx_service", 134, 196, 284, 110, 270),
                                    ("rx_inner", -232, 31, 109, 106, 90)):
        parts = []
        for z, k in ((0, 40), (94, h)):
            parts.append(m.brush((x-3, a, z), (x+3, b, k), NAVY, 8))
        for j in (a, b-4):
            parts.append(m.brush((x-4, j, 38), (x+4, j+4, 97), IRON))
        if name == "rx_service":
            # A solid leaf stops the crab seeing into the passage.
            face = fit("metal/metaldoor032a")
            parts.append(m.brush((x-2, a, 39), (x+2, b, 95),
                                 sides(STEEL, east=face, west=face), 8))
        else:
            parts.append(m.brush((x-1, a, 39), (x+1, b, 95), sides(IRON,
                                 east="metal/metalfence007a", west="metal/metalfence007a")))
        m.entity("func_door", (x, (a+b)//2, h//2), targetname=name, children=parts,
                 movedir=f"0 {angle} 0", lip=-5, speed=93, wait=-1, dmg=0, spawnflags=0,
                 noise1="Doors.Move6", noise2="Doors.FullOpen6")
    t((144, 190, 111), (148, 287, 123), IRON)
    enamel(m, "staff", (150, 238, 117), "east", 61, 13)
    t((144, 163, 45), (149, 187, 81), IRON)
    t((144, 174, 81), (147, 177, 123), STEEL)
    m.entity("func_button", (151, 175, 62), targetname="rx_latch", wait=.45, sounds=3,
             spawnflags=1025, children=[m.brush((149, 167, 52), (154, 183, 72), brass, 8)])
    # The loose pipe sits on the retired gatekeeper's workbench.
    t((234, 202, 33), (270, 291, 37), PINE)
    for x in (237, 262):
        for y in (205, 283):
            t((x, y, 0), (x+5, y+5, 33), STEEL)
    m.finish()
    m.entity("npc_headcrab", (-133, 272, 16), targetname="rx_crab", sleepstate=3,
             angles="0 335 0", spawnflags=0)
    # A drawer clatters inside the shutters. The sound ends when the
    # grille opens. No stock speech or music is started by this relay.
    m.entity("ambient_generic", (-181, 215, 51), targetname="rx_drawer",
             message="physics/metal/metal_box_impact_soft2.wav", health=9, pitch=111,
             pitchstart=111, radius=860, spawnflags=16 | 32)
    m.entity("logic_timer", (3, 185, 87), targetname="rx_ticks", UseRandomTime=1,
             LowerRandomBound=8, UpperRandomBound=18, StartDisabled=0,
             events=[out("OnTimer", "rx_drawer", "PlaySound"),
                     out("OnTimer", "rx_drawer", "PlaySound", delay=.29)])
    m.entity("logic_relay", (64, 264, 44), targetname="rx_unbolt",
             events=[out("OnTrigger", "rx_service", "Open"),
                     out("OnTrigger", "rx_ticks", "Disable")])
    m.entity("logic_relay", (69, 263, 44), targetname="rx_clear",
             events=[out("OnTrigger", "rx_unbolt"), out("OnTrigger", "rx_inner", "Open"),
                     out("OnTrigger", "rx_crab", "Kill")])


def loading_bay(m):
    # An in-world socket rather than a test on the location of the player.
    # Only the battery on this site can close the circuit, even if the
    # entire shelf of physics props is tipped down onto the contact plate.
    t = m.trim
    brass = "metal/metalwall004a"
    t((-257, -23, 15), (-198, -14, 86), NAVY)
    t((-253, -22, 86), (-202, -8, 91), ZINC)
    for x in (-249, -211):
        t((x, -20, 91), (x+3, -14, 118), STEEL)
    t((-256, -21, 114), (-207, -16, 118), IRON)
    t((-256, -60, 34), (-198, -23, 39), brass, 8)
    for x in (-256, -202):
        t((x, -60, 39), (x+4, -23, 45), brass)
        m.girder("yz", (-55, 33), (-20, 11), x, x+4, 4, STEEL)
    t((-247, -24, 56), (-207, -23, 79), STEEL)
    # One visible push switch remains usable from below if the player has
    # the repair skill. The battery route never checks the skill.
    m.entity("func_button", (-227, -26, 69), targetname="rx_bridge", wait=.5,
             sounds=3, spawnflags=1025,
             children=[m.brush((-239, -28, 59), (-215, -24, 76), brass, 8)])
    enamel(m, "volts", (-227, -25, 49), "south", 42, 11)
    m.entity("filter_activator_name", (-233, -38, 96), targetname="rx_correct_cell",
             filtername="rx_battery", Negated=0)
    m.entity("rpm_signal", (-227, -47, 96), targetname="rx_contact")
    m.entity("trigger_once", targetname="rx_terminals", filtername="rx_correct_cell", spawnflags=8,
             children=[m.brush((-253, -63, 38), (-201, -22, 65), TRIGGER)],
             events=[out("OnTrigger", "rx_contact")])
    fixed(m, "items/car_battery01", (-227, -42, 45), 91, name="rx_live_cell",
          solid=0, StartDisabled=1)
    m.entity("logic_relay", (-205, -52, 93), targetname="rx_manual",
             events=[out("OnTrigger", "rx_terminals", "Disable"),
                     out("OnTrigger", "rx_back", "Open", delay=.12)])
    m.entity("logic_relay", (-204, -51, 93), targetname="rx_current",
             events=[out("OnTrigger", "rx_battery", "Kill"),
                     out("OnTrigger", "rx_live_cell", "Enable"),
                     out("OnTrigger", "rx_back", "Open", delay=.12)])
    m.finish()

    # A bench where the van batteries used to charge. Two yellow paint
    # marks and the original voltage plates identify the paired terminals.
    t((-343, -552, 29), (-159, -499, 34), TIMBER)
    t((-344, -549, 9), (-162, -501, 12), ZINC)
    for x in (-339, -170):
        for y in (-549, -506):
            t((x, y, -4), (x+7, y+7, 29), IRON)
    t((-300, -543, 34), (-239, -501, 37), brass)
    enamel(m, "volts", (-268, -497, 26), "north", 42, 11)
    loose(m, "items/car_battery01", (-269, -520, 43.5), 82, name="rx_battery")
    fixed(m, CITY+"tools_wrench01a", (-217, -516, 35), 142, solid=0)
    fixed(m, LAB+"desklamp01", (-325, -535, 45), 51, solid=0)
    m.lamp((-299, -515, 66), WARM, 97, 216)
    t((-334, -557, 58), (-224, -552, 99), PINE)
    for x in (-326, -280, -241):
        t((x, -552, 65), (x+12, -542, 95), IRON)
        t((x+2, -542, 73), (x+10, -539, 91), WHITE)
    m.finish()


def returns(m):
    """From the works to the pharmacy. The loading pen still has its rail.
    Full cases under the hoist, empties on the trolley by the side wall.
    """
    t = m.trim
    # Terminate both service drops at ceramic eyes on the plaster.
    for i, (a, b, h, k, slack) in enumerate((
            ((-81, -550), (9, -21), 198, 172, 16),
            ((-85, -550), (5, -21), 204, 179, 16),
            ((377, -21), (276, -540), 324, 329, 37))):
        key = f"rx_loop{i}"
        for start, end, x, y, z, step in ((key, key+"b", *a, h, -1 if i<2 else 1),
                                          (key+"b", "", *b, k, 1 if i<2 else -1)):
            lo, hi = sorted((y, y+step*19))
            t((x-2, lo, z-3), (x+2, hi, z+2), IRON)
            t((x-3, y-2, z), (x+3, y+2, z+5), WHITE)
            m.entity("move_rope" if end else "keyframe_rope", (x, y, z+3), targetname=start,
                     NextKey=end, Slack=slack, Subdiv=2, MoveSpeed=64, Dangling=0,
                     Breakable=0, Type=0, RopeMaterial="cable/cable", Width=1.4,
                     TextureScale=1, PositionInterpolator=2, Collide=0, Barbed=0)

    # A return chain over the stack. The centre aisle from the
    # charging bench to the receiving window is left clear.
    t((-96, -548, 102), (-82, -266, 111), TRIM)
    t((-96, -548, 111), (-82, -536, 144), IRON)
    t((-95, -356, 111), (-83, -348, 126), IRON)
    t((-98, -273, 99), (-80, -266, 116), STEEL)
    fixed(m, CITY+"pulleywheels_small01", (-89, -321, 97), solid=0)
    for y in (-328, -313):
        t((-90, y, 47), (-88, y+1, 94), IRON)
    fixed(m, CITY+"pulleywheels_small01", (-89, -320, 45), solid=0)
    fixed(m, JUNK+"wood_pallet001a", (-86, -478, 1))
    for y in (-498, -455):
        fixed(m, JUNK+"wood_crate001a", (-84, y, 25))
    loose(m, JUNK+"plasticcrate01a", (-84, -492, 53), 6)
    fixed(m, CITY+"oildrum001", (11, -519, -4))
    fixed(m, CITY+"oildrum001", (12, -488, -4))
    loose(m, JUNK+"plasticbucket001a", (8, -487, 47))
    fixed(m, JUNK+"pushcart01a", (-383, -214, 30), 89)
    # Utilities on the old party wall follow the impression of the
    # removed roof. A supply elbow turns down into the boiler wall.
    fixed(m, CITY+"gasmeter001a", (-403, -272, 62), 0, solid=0)
    fixed(m, CITY+"gasmeterpipes001a", (-403, -272, 137), 0, solid=0)
    for z in (168, 179):
        t((-409, -548, z), (-403, -272, z+5), IRON)
        t((-409, -548, z), (-205, -542, z+5), IRON)
    for y in (-408, -511):
        t((-416, y, 165), (-400, y+5, 187), STEEL)
    # Support the chimney's ash hatch with a raised threshold.
    t((195, -301, 7), (228, -296, 45), IRON)
    t((198, -296, 11), (225, -292, 42), NAVY)
    t((217, -292, 23), (225, -289, 26), STEEL)
    t((182, -306, -4), (239, -284, 7), GRANITE)
    fixed(m, CITY+"gasmeter003a", (65, -316, 53), 90, solid=0)
    fixed(m, JUNK+"bicycle01a", (391, -121, 18), 265)
    fixed(m, JUNK+"trashbin01a", (375, -306, 16))
    m.finish()
    # Cobbled access strip tracks the cart wheels from the gate to the
    # drain. The change in setts is shallow enough for a hand truck.
    for x in (158, 238):
        t((x, -277, -4), (x+26, -25, -3), sides(STONE, top=GRANITE))
    for x in (89, 298):
        t((x, -556, 151), (x+9, -309, 159), STEEL)
    m.finish()


def traces(m):
    # The shift rota on the common landing, dirty marks near the hoist,
    # and the wear of many feet at the counter.
    for pt, tex in (((364, 351, 164), "decal_posters003a"),
                    ((283, 173, 207), "decal_posters005a"),
                    ((42, 149, 226), "decal_signfire002a"),
                    ((124, 39, 161), "decalrug005a"), ((-341, 115, 161), "decalrug003a"),
                    ((-248, 265, 161), "decalrug001a"),
                    ((-415, -443, 68), "decalgraffiti007a"),
                    ((-415, -146, 74), "decalgraffiti005a"),
                    ((-66, -241, -3), "decalconcretedrain001a"),
                    ((174, -334, 71), "plaster017a"),
                    ((-132, -9, 163), "plaster015a"), ((-53, -9, 71), "plaster016a"),
                    ((-415, 266, 81), "decal_posters001a"), ((106, 9, 78), "plaster014a")):
        m.entity("infodecal", pt, texture="decals/"+tex)
    t = m.trim
    fixed(m, CITY+"gasmeter002a", (283, 248, 159), 0, solid=0)
    for x in (291, 304):
        t((x, 345, 80), (x+3, 349, 304), STEEL)
    for z in (149, 244):
        t((290, 341, z), (309, 352, z+4), IRON)
    # The stair wall follows the soffit of the return flight. Do not
    # leave a low cavity where a player can squeeze under the nosings.
    m.detail.append(m.prism("yz", [(101, 74), (229, 74), (101, 143)],
                            353, 414, WASH))
    for x in (287, 412):
        t((x-2, 233, 80), (x+2, 352, 88), BASE)
    t((282, 345, 80), (416, 352, 87), BASE)
    m.finish()
    # The common radio faces the table. Stock records and parcels have
    # followed Barta from the shop to the desk beyond the bed.
    fixed(m, HOUSE+"furniture_cabinetdrawer01a", (-158, 161, 189), 180)
    fixed(m, LAB+"citizenradio", (-159, 153, 218), 181, solid=0)
    fixed(m, LAB+"frame002a", (-157, 181, 218), 174, solid=0)
    fixed(m, CITY+"frame002a", (-348, 191, 233), 270, solid=0, skin=4)
    fixed(m, LAB+"frame001a", (-165, 191, 251), 270, solid=0)
    fixed(m, CITY+"hospital_cart01", (-382, 243, 177), 6)
    loose(m, JUNK+"garbage_glassbottle001a", (-377, 244, 204), 17)
    fixed(m, HOUSE+"furniture_desk01a", (-276, 326, 180), 270)
    fixed(m, LAB+"clipboard", (-259, 319, 200.6), 167, solid=0)
    fixed(m, LAB+"desklamp01", (-301, 327, 211), 310, solid=0)
    m.lamp((-290, 309, 221), WARM, 32, 152)
    fixed(m, CITY+"suitcase001a", (-339, 227, 170), 164)
    loose(m, HOUSE+"furniture_chair01a", (-265, 285, 181), 77)
    # Records have been kept even after the windows came down.
    for i, y in enumerate((27, 31, 35, 39, 43)):
        fixed(m, LAB+("bindergraylabel01a" if i%2 else "bindergreenlabel"),
              (-407, y, 98), 0, solid=0)
    m.finish()


def clinic(m):
    """Changes the player can see on a return visit, even from the yard."""
    # The confiscation order is tied to the dispensary glass. Re-opening
    # brings out a green hours plate above the grille. Only one can apply.
    m.entity("func_brush", (-276, 128, 74), targetname="rx_seal", StartDisabled=1, solidity=1,
             children=[m.brush((-290, 127, 56), (-262, 129, 92),
                               sides(WHITE, south=fit("city27/rail/impound"),
                                     north=fit("city27/rail/impound")), 8)])
    m.entity("func_brush", (-232, 70, 118), targetname="rx_night_bell", StartDisabled=1, solidity=1,
             children=[m.brush((-243, 34, 111), (-221, 106, 127),
                               sides(NAVY, east=fit("city27/rail/one_patient", 512, 128),
                                     west=fit("city27/rail/one_patient", 512, 128)), 8)])
    # The empty shelf stays empty after the case is given away.
    fixed(m, "items/healthkit", (-394, 23, 43), 24, solid=0, name="rx_reserve")


def lighting(m):
    m.entity("light_environment", (6, -171, 412), angles="0 142 0", pitch=-47,
             _light="255 226 181 552", _ambient="170 196 231 137", _lightHDR="-1 -1 -1 1",
             _ambientHDR="-1 -1 -1 1", _lightscaleHDR=1, _AmbientScaleHDR=1, SunSpreadAngle=3)
    m.entity("env_tonemap_controller", (204, 122, 50), targetname="city_tone")
    m.entity("env_soundscape", (23, -209, 88), soundscape="d1_trainstation.QuietCourtyard", radius=896)
    for at in ((210, 212, 82), (-181, 218, 83), (-93, 116, 242)):
        m.entity("env_soundscape", at, soundscape="d1_trainstation.Appartments", radius=429)
    for at in ((211, 180, 68), (380, 200, 201), (-205, 262, 66), (-313, 62, 69),
               (-16, 67, 68), (-206, -241, 76), (136, 65, 225), (-230, 119, 226)):
        m.entity("env_cubemap", at, cubemapsize=0)
    for x, y, h, color, power, r in (
            (216, 222, 144, WARM, 65, 206), (213, 61, 144, WARM, 58, 195),
            (349, 237, 304, NEUTRAL, 123, 337), (144, 92, 304, WARM, 104, 241),
            (-54, 122, 304, NEUTRAL, 97, 280), (-263, 121, 304, NEUTRAL, 83, 235),
            (-272, 274, 304, WARM, 59, 230), (-300, 74, 144, WARM, 114, 207),
            (-242, 274, 144, PUBLIC, 114, 280), (6, 230, 144, PUBLIC, 180, 314),
            (-111, 64, 144, NEUTRAL, 92, 272)):
        m.prop(CITY+"lamp_bell_on", (x, y, h-17), solid=0)
        m.lamp((x, y, h-39), color, power, r)


def routes(m):
    for x, y in ((214, 270), (214, 140), (215, 64), (209, -82), (346, -105),
                 (310, -207), (132, -212), (28, -74), (1, -222), (-195, -113), (-333, -75),
                 (-298, -211), (-159, -239), (-232, -415), (-309, -444), (-17, -408)):
        m.node(x, y, 6)
    for x, y, h in ((314, 64, 5), (314, 161, 46), (314, 275, 85), (387, 274, 85),
                    (387, 165, 127), (387, 63, 166), (238, 61, 166), (115, 90, 166),
                    (-55, 95, 166), (-205, 100, 166), (-317, 143, 166), (-224, 253, 166)):
        m.node(x, y, h)
    # The two sliding grilles admit navigation links, with route
    # feasibility checked by the NPC against their current positions.
    for x, y in ((-281, 74), (-350, 47)):
        m.node(x, y, 6)
    for x, y in ((68, 236), (-52, 254), (-218, 276), (-333, 271), (-176, 172),
                 (-90, 159), (-151, 61), (-31, 65), (65, 90)):
        m.node(x, y, 6)


def chemist():
    m = District("sky_day01_04")
    fabric(m)
    arcade(m)
    yard(m)
    counter(m)
    shutters(m)
    loading_bay(m)
    returns(m)
    rooms(m)
    traces(m)
    clinic(m)
    lighting(m)
    routes(m)
    return m
