"""Relief shift wash house. The street door is for callers. Clean linen
goes through the far door, away from the drain and the incoming carts.
The counter looks into a north-lit shed over a low wire screen.
"""
from __future__ import annotations

from architecture import District, CLIP, SKY, Surface, sides, out, wall
from civic import enamel, INVISIBLE
from doorways import portal
from pump import main as pipe
from railway import (BASE, CEILING, GRANITE, IRON, NAVY, NEUTRAL, PUBLIC,
                     STEEL, TIMBER, TRIM, WARM, WHITE, ZINC)


RED = "brick/brickwall031a"
SOOT = "brick/brickwall014a"
TILE = "tile/tilewall006a"
OLD = "tile/tilewall006d"
OIL = "tile/tilefloor008a"
IVORY = "tile/tilefloor009a"
WET = "concrete/concretefloor011a"
WIRE = "metal/metalfence007a"
YELLOW = "metal/metalwall004a"
GLASS = Surface("glass/glasswindow007a", .18, .18)
CITY, LAB, JUNK = "props_c17/", "props_lab/", "props_junk/"
SHOP = "props_wasteland/"


def pendant(m, x, y, h, support, rgb, power, radius):
    m.trim((x-1, y-1, h), (x+1, y+1, support), IRON)
    m.prop(CITY+"light_industrialbell01_on", (x, y, h), solid=0)
    m.lamp((x, y, h-29), rgb, power, radius)


def entry_end(m, y, x, facing, h):
    """Countersunk jambs. The eight-unit pocket belongs to the door leaf."""
    north = facing == "north"
    sy = 1 if north else -1
    def band(a, b):
        return tuple(sorted((y+a*sy, y+b*sy)))
    m.structural((-648, band(-32, -8)[0], 0), (648, band(-32, -8)[1], h), RED)
    wall(m, "x", band(-8, 16), -624, 624, 0, h, RED, [(x-57, x+57, 0, 118)])
    for a, b in ((-624, x-57), (x+57, 624)):
        m.trim((a, band(16, 19)[0], 0), (b, band(16, 19)[1], 80), OLD)
        m.trim((a, band(19, 20)[0], 74), (b, band(19, 20)[1], 80), OIL)
        m.trim((a, band(19, 20)[0], 0), (b, band(19, 20)[1], 8), BASE)
    # The wall face is 16 units in from the leaf. Hang the plate
    # here, clear of the brickwork, on the two lintel bolts.
    enamel(m, "gw_yard" if north else "gw_linen", (x, y+20*sy, 139), facing, 112, 25, thickness=4)
    for d in (-1, 1):
        p = x+d*57
        m.trim((p-3, band(4, 20)[0], 0), (p+3, band(4, 20)[1], 119), STEEL)
    m.trim((x-60, band(4, 20)[0], 114), (x+60, band(4, 20)[1], 121), STEEL)


def fabric(m):
    b, t = m.structural, m.trim
    b((-648, -672, -32), (648, -168, 0), sides(top=IVORY))
    b((-648, -168, -32), (648, 672, 0), sides(top=WET))
    b((-648, -672, 176), (648, -184, 200), sides(bottom=CEILING))
    # On the two short walls the doors are intentionally out of line.
    entry_end(m, -640, -224, "north", 176)
    entry_end(m, 640, 256, "south", 330)
    portal(m, "wash", "wash", "north", entry_yaw=65)
    portal(m, "wash", "linen", "south", locked=True)
    m.entity("logic_relay", (258, 591, 84), targetname="gw_linen", spawnflags=2,
             events=[out("OnTrigger", "rpm_d_linen_use", "Unlock")])

    # Glazed side lights above the lockers let the porch stay low.
    for side in (-1, 1):
        def band(a, c):
            return tuple(sorted((a*side, c*side)))
        def strip(a, c, y0, y1, z0, z1, mat, place=t):
            lo, hi = band(a, c)
            place((lo, y0, z0), (hi, y1, z1), mat)
        windows = [(-560, -416, 92, 154), (-352, -226, 92, 154)]
        wall(m, "y", band(624, 648), -648, -168, 0, 176, RED, windows)
        for a, c, low, high in windows:
            strip(648, 664, a, c, low, high, SKY, b)
            strip(632, 634, a, c, low, high, sides(**{("east" if side < 0 else "west"): GLASS}))
            strip(615, 636, a-5, c+5, 88, 93, GRANITE)
            strip(626, 634, a, c, 130, 134, NAVY)
            for i in range(5):
                y = a+(c-a)*i/4
                strip(626, 634, y-2, y+2, low, high, NAVY)
        strip(624, 648, -168, 648, 0, 330, RED, b)
        strip(620, 624, -624, -168, 0, 84, TILE)
        strip(620, 624, -168, 624, 0, 84, OLD)
        strip(618, 620, -624, 624, 78, 84, OIL)
        strip(618, 620, -624, 624, 0, 8, BASE)
        strip(616, 624, -168, 624, 200, 208, BASE)
    # Real returns and two openings control visibility to the machines.
    wall(m, "x", (-184, -152), -624, 624, 0, 176, RED,
         [(-558, -384, 0, 137), (-306, 68, 44, 107), (176, 392, 0, 137)])
    b((-648, -184, 176), (648, -152, 330), RED)
    for a, c in ((-624, -558), (-384, -306), (68, 176), (392, 624)):
        t((a, -189, 0), (c, -184, 82), TILE)
        t((a, -191, 75), (c, -189, 82), OIL)
    t((-306, -187, 0), (68, -184, 44), OLD)
    t((-309, -192, 42), (71, -149, 46), GRANITE)
    t((-306, -163, 46), (-78, -161, 107), sides(north=WIRE, south=WIRE))
    # A sliding shutter separates the clerk from the glare off the drums.
    t((-79, -187, 46), (68, -179, 108), NAVY)
    for z in (49, 104):
        t((-175, -191, z), (71, -187, z+3), STEEL)
    t((-73, -191, 70), (-70, -187, 83), TRIM)
    for x in (-306, -230, -154, -78, -2, 68):
        t((x-2, -167, 46), (x+2, -159, 109), STEEL)
    for a, c in ((-558, -384), (176, 392)):
        for x in (a, c):
            t((x-4, -194, 0), (x+4, -146, 138), BASE)
            t((x-6, -195, 103), (x+6, -145, 114), GRANITE)
        t((a-14, -194, 135), (c+14, -145, 142), GRANITE)
        for x, d in ((a, 1), (c, -1)):
            m.detail.append(m.prism("xz", [(x, 110), (x+d*39, 136), (x, 136)], -191, -149, RED))
        t((a, -193, 0), (c, -148, 1), OIL)
    enamel(m, "gw_wet", (-471, -196, 152), "south", 78, 18, thickness=12)
    m.finish()


def roof(m):
    # Three successive sawtooth bays. A real opening between the high
    # edge and each gutter lights the glass and the floor beneath.
    t = m.trim
    m.structural((-624, -152, 330), (624, 648, 352), SKY, 32)
    for y in (-160, 104, 368):
        m.detail.append(m.prism("yz", [(y, 220), (y+210, 304), (y+210, 320), (y, 236)],
                                -624, 624, ZINC, 24))
        t((-624, y+210, 307), (624, y+223, 320), IRON)
        t((-623, y+216, 222), (623, y+218, 308), sides(south=GLASS, north=GLASS))
        t((-624, y+216, 218), (624, y+266, 226), IRON)
        t((-624, y+212, 266), (624, y+221, 270), STEEL)
        for x in range(-600, 601, 60):
            t((x-2, y+211, 221), (x+2, y+222, 308), STEEL)
        for x in (-612, -386, -130, 126, 382, 612):
            m.girder("yz", (y, 218), (y+216, 303), x-4, x+4, 8, IRON)
            t((x-4, y+208, 210), (x+4, y+216, 306), IRON)
            t((x-4, y, 207), (x+4, y+216, 213), IRON)
            for u in (64, 136):
                m.girder("yz", (y+u, 210), (y+u+74, 218+(u+74)*.39), x-2, x+2, 4, STEEL)
                t((x-2, y+u+72, 210), (x+2, y+u+76, 218+(u+74)*.39), STEEL)
        t((-624, y+222, 204), (624, y+238, 216), IRON)
        t((-624, y+219, 202), (624, y+241, 205), TRIM)
        for x in (-617, -129, 615):
            t((x-6, y+223, 0), (x+6, y+235, 205), IRON)
            t((x-10, y+219, 0), (x+10, y+239, 27), BASE)
            for sign in (-1, 1):
                if abs(x+sign*46) >= 624:
                    continue
                m.girder("xz", (x, 165), (x+sign*46, 204), y+227, y+232, 6, STEEL)
        m.finish()


def issue(m):
    t = m.trim
    # Bring the record of the two workers right up to the visitor.
    # Nelli's standing position is (-36,-278), just behind the low top.
    t((-337, -320, 0), (77, -300, 37), TILE)
    t((-342, -324, 37), (82, -295, 40), TIMBER, 8)
    t((-336, -322, 0), (76, -320, 7), OIL)
    t((-328, -322, 15), (69, -320, 19), OIL)
    t((-337, -315, 40), (77, -309, 45), STEEL)
    t((-335, -316, 97), (77, -308, 103), STEEL)
    t((-337, -319, 103), (81, -304, 112), TIMBER)
    # The right-hand grille is rolled up. The left is still closed,
    # just high enough to slide a basket underneath.
    for x in (-329, -254, -175, -104, 72):
        t((x-2, -314, 45), (x+2, -310, 98), STEEL)
    t((-328, -313, 62), (-104, -311, 97), sides(south=WIRE, north=WIRE))
    t((-331, -314, 60), (-102, -310, 63), NAVY)
    for x in (-327, -105, 71):
        t((x-2, -316, 110), (x+2, -310, 176), IRON)
    for left in (-337, 64):
        t((left, -308, 0), (left+11, -188, 38), TILE)
        t((left-1, -295, 38), (left+12, -189, 41), TIMBER)
    enamel(m, "gw_issue", (-19, -322, 118), "south", 116, 27, thickness=9)
    enamel(m, "gw_return", (-220, -322, 118), "south", 116, 27, thickness=9)
    enamel(m, "gw_jobs", (29, -325, 27), "south", 30, 15, thickness=5)
    # Numbered bins and tie rails for the folded clothes.
    for x in (-297, -239, -181):
        for z in (9, 31, 53, 75):
            t((x, -220, z), (x+58, -190, z+2), TIMBER)
        for dx in (0, 56):
            t((x+dx, -219, 0), (x+dx+2, -192, 78), NAVY)
    m.prop(SHOP+"laundry_basket002", (-268, -246, 24), 12, kind="dynamic_override")
    m.prop(LAB+"clipboard", (-85, -305, 40.8), 4, kind="dynamic_override", solid=0)
    m.prop(CITY+"tools_pliers01a", (67, -246, 42), 26, solid=0, kind="dynamic_override")
    for x, y, z, a in ((-283, -209, 58, 263), (-271, -208, 58, 267),
                       (-213, -204, 36, 44), (-162, -210, 80, 211)):
        m.prop(JUNK+"shoe001a", (x, y, z), a, solid=0, kind="dynamic_override")
    m.prop(JUNK+"garbage_coffeemug001a", (68, -274, 46), -121, kind="physics", spawnflags=1)
    # A continuous green band running in from the two doors.
    for x in (-313, -147):
        t((x, -622, 0), (x+10, -323, .4), OIL)
    t((-313, -332, .4), (-137, -322, .8), OIL)
    t((-624, -420, 0), (-313, -410, .4), OIL)
    t((-137, -420, 0), (616, -410, .4), OIL)
    for x in (-513, 434):
        m.prop(CITY+"bench01a", (x, -584, 20), 90, kind="dynamic_override")
    for x in (-607, 607):
        angle = 0 if x < 0 else 180
        for y in (-524, -472, -420, -295, -243):
            m.prop(CITY+"lockers001a", (x, y, 36.4), angle, kind="dynamic_override")
        m.prop(CITY+"furnitureradiator001a", (x, -354, 20), angle, kind="dynamic_override")
    # Damaged half of a bench, repurposed for incoming laundry.
    m.prop(SHOP+"laundry_cart001", (402, -268, 20), -16, kind="dynamic_override")
    m.prop(SHOP+"laundry_basket001", (467, -299, 24), 37, kind="physics", spawnflags=1)
    m.prop(SHOP+"laundry_basket002", (-364, -555, 23), -11, kind="dynamic_override")
    for x in (-378, 198, 488):
        t((x-3, -624, 153), (x+3, -188, 176), NAVY)
        t((x-6, -624, 151), (x+6, -188, 154), TRIM)
    for x in (-432, 80, 384):
        t((x-2, -624, 6), (x+2, -614, 171), ZINC)
    m.prop("props_pipes/pipeset02d_512_001a", (-175, -616, 162), solid=0)
    m.entity("infodecal", (123, -623, 92), texture="decals/decal_posters001a")
    m.entity("infodecal", (-433, -623, 98), texture="decals/decal_signfire001a")
    # A lower warm pendant lights the open wicket, away from the grille.
    pendant(m, -72, -372, 151, 176, WARM, 99, 308)
    pendant(m, 327, -409, 164, 176, NEUTRAL, 145, 420)
    pendant(m, -486, -390, 163, 176, NEUTRAL, 134, 407)
    m.lamp((-67, -353, 88), NEUTRAL, 28, 196)
    m.lamp((-175, -525, 122), PUBLIC, 83, 331)
    m.finish()


def wet_bay(m):
    # The cast iron mains start high up on the west wall and drop
    # over the dryers. Clear the diagonal ties under the roof beam
    # and leave the long drainage trench walkable.
    t = m.trim
    for y in (-56, 87, 230):
        m.prop(SHOP+"laundry_dryer001", (-582, y, 60.7))
        t((-620, y-36, 0), (-548, y+36, 4), BASE)
        t((-593, y-5, 94), (-583, y+5, 169), ZINC)
        t((-597, y-9, 141), (-579, y+9, 146), IRON)
    for h, colour in ((171, STEEL), (151, ZINC)):
        pipe(m, "y", -151, 624, -588, h, 6, colour, (-110, 114, 392, 557))
    for y in (10, 183):
        t((-385, y-54, 0), (-285, y+54, 7), BASE)
        t((-377, y-52, 7), (-293, y+52, 9), TRIM)
        m.prop(SHOP+"laundry_washer001a", (-335, y, 44), 180)
        t((-297, y-6, 57), (-287, y+6, 151), ZINC)
        pipe(m, "x", -591, -288, y, 151, 5, ZINC, (-533, -299))
        m.prop("props_pipes/valve003", (-293, y, 91), angles=(90, 180, 0), solid=0)
    # Recessed channel with transverse grates. Their slots are actually
    # above a dark bed so the drain holds up at a grazing angle.
    for x in (-481, -441):
        t((x, -110, 0), (x+6, 470, 1.25), GRANITE)
    for y in range(-110, 466, 96):
        t((-475, y, 0), (-441, y+96, .5), IRON)
        t((-475, y, .5), (-441, y+4, 1.35), STEEL)
        t((-475, y+4, 1), (-441, y+96, 1.25), sides(top="metal/metalgrate013a"))
    t((-475, 466, 0), (-441, 470, 1.35), STEEL)
    # Folding bench at the far end, under the drying ropes.
    m.prop(SHOP+"laundry_cart002", (-551, 451, 22), 109, kind="physics", spawnflags=1)
    m.prop(SHOP+"laundry_cart001", (-361, 408, 20), 6, kind="dynamic_override")
    m.prop(SHOP+"laundry_basket001", (-281, 387, 23), -31, kind="physics", spawnflags=1)
    m.prop(SHOP+"laundry_washer003", (-459, 576, 28))
    m.prop(SHOP+"laundry_washer003", (-316, 576, 28))
    for y in (376, 524):
        for x in (-612, -76):
            t((x-2, y-3, 163), (x+2, y+3, 211), STEEL)
        t((-616, y-3, 198), (-70, y+3, 202), STEEL)
        m.prop("city27/washline", (-612, y, 179), solid=0)
    m.entity("ambient_generic", (-415, 183, 71), message="ambient/machines/city_ventpump_loop1.wav",
             health=4, pitch=91, pitchstart=91, radius=451, spawnflags=0)
    m.finish()


def roller(m):
    # Steam mangle. Feed board on the wet side, two pressure screws
    # and the weighted guard above it, take-off table facing the racks.
    t = m.trim
    t((22, 32, 0), (232, 167, 5), BASE)
    t((42, 53, 5), (214, 145, 25), STEEL)
    for x in (44, 211):
        m.detail.append(m.prism("yz", [(47, 5), (154, 5), (123, 108), (80, 108)],
                                x-10, x+10, NAVY))
        t((x-14, 57, 16), (x+14, 141, 22), ZINC)
        t((x-12, 75, 103), (x+12, 127, 111), IRON)
        t((x-4, 97, 100), (x+4, 105, 126), STEEL)
        t((x-13, 98, 125), (x+13, 104, 129), IRON)
    for z, r, colour in ((43, 17, ZINC), (77, 17, WHITE)):
        pipe(m, "x", 53, 202, 101, z, r, colour)
        for a in (23, 221):
            pipe(m, "x", a, a+11, 101, z, 9, IRON, (a+6,))
    for y in (10, 118):
        t((54, y, 56), (201, y+74, 60), ZINC)
        for x in (66, 189):
            m.girder("yz", (55 if y == 10 else 143, 21), (y+5 if y == 10 else y+68, 57),
                     x-3, x+3, 6, STEEL)
    t((58, 34, 72), (196, 39, 79), YELLOW)
    for x in (61, 192):
        t((x-2, 34, 60), (x+2, 39, 87), IRON)
        t((x-2, 34, 85), (x+2, 87, 89), IRON)
    t((42, 85, 95), (215, 118, 102), NAVY)
    # A canvas cover just coming out at the back.
    t((86, 113, 60), (153, 194, 62), OLD)
    t((86, 192, 13), (153, 194, 61), OLD)
    t((87, 194, 20), (152, 195, 24), NAVY)
    t((25, 126, 10), (33, 134, 174), STEEL)
    pipe(m, "x", -591, 30, 130, 173, 4, STEEL, (-492, -90, 20))
    m.prop("props_pipes/valve001", (28, 132, 72), 90, solid=0)
    # One simple convex player hull around the teeth. Retain the open
    # sight lines above both belts, including the sign on the other side.
    t((23, 22, 0), (233, 179, 94), CLIP)
    m.entity("ambient_generic", (137, 99, 104), message="ambient/machines/spin_loop.wav",
             health=3, pitch=73, pitchstart=73, radius=322, spawnflags=0)
    m.finish()


def drying(m):
    t = m.trim
    # Directory read on entering from the counter, directly below the beam.
    for x in (312, 393):
        t((x-1, 64, 146), (x+1, 66, 203), NAVY)
    enamel(m, "gw_dry", (352, 62, 136), "south", 98, 24, back=True, thickness=5)

    # The high rail and the small repair bench form an L. The last and
    # the ruined right shoe are use targets, not physics loot.
    t((394, 184, 0), (601, 226, 7), BASE)
    for x in (404, 497, 588):
        t((x-5, 186, 7), (x+5, 223, 38), STEEL)
    t((394, 183, 16), (601, 225, 20), TIMBER)
    t((387, 177, 38), (605, 231, 42), TIMBER, 8)
    t((391, 224, 42), (601, 228, 99), NAVY)
    for x in (398, 593):
        t((x-2, 221, 42), (x+2, 230, 109), IRON)
        t((x-2, 174, 103), (x+2, 224, 107), IRON)
    t((394, 183, 105), (598, 228, 109), TIMBER)
    enamel(m, "gw_repair", (449, 220, 87), "south", 80, 18, thickness=4)
    # The last has a flat foot for riveting and an upturned heel horn.
    t((433, 179, 42), (460, 202, 46), IRON)
    t((444, 187, 46), (451, 195, 58), IRON)
    m.detail.append(m.prism("xz", [(433, 58), (453, 54), (459, 58), (456, 62),
                                    (439, 62), (433, 60)], 186, 195, STEEL, 8))
    t((454, 183, 45), (466, 196, 49), ZINC)
    m.prop(CITY+"tools_pliers01a", (480, 195, 42.8), 56, kind="physics", spawnflags=1)
    m.prop(CITY+"tools_wrench01a", (560, 191, 43), 75, kind="physics", spawnflags=1)
    m.prop(JUNK+"shoe001a", (523, 195, 47), -17, solid=0, kind="dynamic_override")
    m.prop(JUNK+"shoe001a", (531, 202, 47), -32, solid=0, kind="dynamic_override")
    for x in (498, 518, 541, 566):
        t((x, 218, 69), (x+2, 225, 72), WHITE)
    m.prop(CITY+"light_domelight02_on", (447, 195, 104), solid=0)
    m.lamp((444, 168, 84), WARM, 31, 173)
    m.entity("func_button", (447, 185, 56), targetname="gw_last", spawnflags=1025, wait=.65, sounds=0,
             children=[m.brush((417, 173, 42), (484, 207, 72), INVISIBLE)])
    m.entity("ambient_generic", (447, 167, 58), targetname="gw_hammer",
             message="physics/metal/metal_box_impact_hard1.wav", health=8, radius=500,
             pitch=115, pitchstart=115, spawnflags=48)
    # The highest shelf catches the eaves light. The low return carries
    # three intact pairs and a single boot above the little brass label.
    for y in (334, 428, 510, 588):
        t((555, y-2, 0), (559, y+2, 136), NAVY)
        t((610, y-2, 0), (614, y+2, 136), NAVY)
        t((555, y-2, 130), (616, y+2, 135), STEEL)
    t((610, 333, 7), (614, 590, 131), STEEL)
    for h in (12, 30, 49, 78):
        t((549, 331, h), (614, 593, h+3), TIMBER)
        t((547, 331, h), (549, 593, h+3), STEEL)
    for y, z, a in ((359, 38, 154), (368, 38, 160), (558, 57, 143),
                    (567, 57, 165), (531, 20, 175), (523, 20, 179)):
        m.prop(JUNK+"shoe001a", (568, y, z), a, solid=0, kind="dynamic_override")
    # A shaft and hooks let the shoes dry clear of the back wall.
    pipe(m, "y", 331, 592, 587, 109, 3, STEEL, (339, 580))
    for y in (354, 381, 408, 435, 462, 489, 516, 543, 570):
        t((582, y-1, 94), (584, y+1, 109), IRON)
        t((577, y-1, 94), (584, y+1, 96), IRON)
    enamel(m, "gw_eleven", (546, 469, 85), "west", 76, 17, thickness=11)
    m.prop(JUNK+"shoe001a", (557, 467, 56.9), 101, kind="dynamic_override",
           solid=0, name="gw_old_shoe", DisableBoneFollowers=1)
    m.entity("func_button", (563, 467, 61), targetname="gw_rail", spawnflags=1025, wait=.65, sounds=0,
             children=[m.brush((542, 429, 52), (594, 508, 78), INVISIBLE)])
    t((523, 456, 124), (610, 478, 128), NAVY)
    m.prop(CITY+"light_domelight02_on", (537, 467, 124), solid=0)
    m.lamp((501, 461, 74), NEUTRAL, 21, 153)
    # The cart and sheets draw a line north to the delivery exit.
    m.prop(SHOP+"laundry_cart002", (103, 475, 22), 107, kind="physics", spawnflags=1)
    m.prop(SHOP+"laundry_basket002", (-34, 571, 23), -14, kind="dynamic_override")
    m.prop(SHOP+"laundry_basket001", (33, 553, 23), 26, kind="physics", spawnflags=1)
    for y in (355, 570):
        # A floor post on the service edge would obstruct the drying
        # shelf. Suspend that end of the rail from the roof instead.
        t((-127, y-3, 0), (-123, y+3, 199), NAVY)
        t((409, y-3, 198), (413, y+3, 214), NAVY)
        t((403, y-6, 206), (419, y+6, 209), IRON)
        t((-129, y-3, 194), (415, y+3, 199), IRON)
        m.prop("city27/washline", (-125, y, 191), solid=0)
    for x in (194, 315):
        t((x, 307, 0), (x+7, 623, .45), OIL)
    m.finish()


def systems(m):
    m.entity("info_player_start", (-224, -522, 4), angles="0 65 0")
    m.entity("light_environment", (356, 153, 165), angles="0 231 0", pitch=-49,
             _light="255 227 196 545", _ambient="167 198 230 176", _lightHDR="-1 -1 -1 1",
             _ambientHDR="-1 -1 -1 1", _lightscaleHDR=1, _AmbientScaleHDR=1, SunSpreadAngle=4)
    m.entity("env_tonemap_controller", (54, -396, 132), targetname="city_tone")
    m.entity("env_soundscape", (-18, -87, 93), radius=2200, soundscape="d1_canals_pipe_chamber")
    for x, y, z in ((-231, -420, 68), (305, -267, 65), (290, 72, 58), (-459, 219, 69),
                    (33, 326, 55), (439, 412, 64)):
        m.entity("env_cubemap", (x, y, z), cubemapsize=0)
    for x, y, rgb, power in ((-444, 72, NEUTRAL, 230), (-356, 336, PUBLIC, 263),
                             (52, 72, WARM, 248), (440, 72, NEUTRAL, 206),
                             (313, 336, NEUTRAL, 268), (36, 515, WARM, 71)):
        pendant(m, x, y, 176, 209, rgb, power, 493)
    m.lamp((93, -101, 120), PUBLIC, 122, 337)
    m.lamp((512, 370, 152), PUBLIC, 73, 276)
    m.lamp((-43, 461, 113), WARM, 101, 319)
    # The clerk has a separate enclosure behind the wicket. No walking
    # link crosses the top of the counter. Keep a central cart aisle,
    # a loop around each side of the machine and access to both exits.
    for x in (-189, -37, 26):
        m.node(x, -260, 6, zone="counter")
    for x in (-513, -383, -224, -43, 115, 294, 498):
        m.node(x, -499, 6)
        m.node(x, -377, 6)
    for x in (-468, 266):
        for y in (-250, -165, -80):
            m.node(x, y, 6)
    for x in (-381, -185, -47, 109, 438, 552):
        m.node(x, -80, 6)
    for y in (47, 177, 319, 477):
        for x in (-455, -189, -48):
            m.node(x, y, 6)
    for x in (-312, 63, 195, 311, 443, 504):
        m.node(x, 271, 6)
    for y in (61, 135):
        for x in (300, 420, 551):
            m.node(x, y, 6)
    for x in (211, 326, 475):
        for y in (391, 502, 562):
            m.node(x, y, 6)
    m.node(255, 527, 6)


def wash_house():
    m = District("sky_day01_04")
    fabric(m)
    roof(m)
    issue(m)
    wet_bay(m)
    roller(m)
    drying(m)
    systems(m)
    return m
