"""West Parcels, Canal Nine. A three-road tram shed converted to a post office.

The official route runs from the wicket past returns, through the cross
gate and up to records. The original inspection pit still goes right under
the gate. The staff walk along the east wall links both ends upstairs.
"""
from __future__ import annotations

from architecture import District, ND, SKY, CLIP, Surface, fit, sides, out
from civic import enamel, rail, stairs
from doorways import platform, portal
from railway import (BASE, BRICK, CEILING, CMU, CONC, CORNICE, CURB, GRANITE,
                     IRON, LIME, NAVY, NEUTRAL, PLASTER, PUBLIC, SLABS, STEEL,
                     TIMBER, TRIM, WARM, WHITE, ZINC)

SOOT = "brick/brickwall031a"
FIRED = "brick/brickwall014a"
SCREED = "concrete/concretefloor011a"
PAINT = "plaster/plasterwall017a"
CHECKER = "metal/metalfloor007a"
MESH = "metal/metalfence007a"
GRATE = "metal/metalgrate013a"
YELLOW = "metal/metalwall004a"
PATINA = "metal/metalwall032a"
GLASS = "glass/glasswindow007a"
CITY, JUNK, LAB = "props_c17/", "props_junk/", "props_lab/"
RIDGE = 380
LOFT = 144
PIT = -96


def shell(m):
    b = m.structural
    # Only the middle road retains its pit. 62 HU between rail heads
    # matches the tracks out on Terez. Thick floor under the clerk's desk
    # and the western loading bench, open trench through the customs wall.
    for a, c in ((-384, -29), (29, 384)):
        b((a, -968, -120), (c, 1072, 0), sides(BASE, top=SCREED))
    for a, c in ((-968, -856), (252, 1072)):
        b((-29, a, -120), (29, c, 0), sides(BASE, top=SCREED))
    b((-29, -856, -120), (29, 252, PIT), sides(top=SLABS))
    b((-29, -423, -14), (29, -354, 0), BASE)
    for a, c in ((-384, -360), (360, 384)):
        b((a, -944, 0), (c, 1056, 304), SOOT)
    for a, c in ((-968, -944), (1056, 1072)):
        b((-384, a, 0), (384, c, 304), FIRED)
        m.solids.append(m.prism("xz", [(-384, 304), (384, 304), (0, 400)], a, c, SOOT))
    # Parallel timber soffits with a continuous lantern above the ridge.
    # Keep the seams on the 4:1 pitch and seal the ends against masonry.
    for s in (-1, 1):
        section = [(384*s, 280), (96*s, 352), (96*s, 376), (384*s, 304)]
        m.solids.append(m.prism("xz", section, -944, 1056, TIMBER, 32))
    for a, c in ((-108, -96), (96, 108)):
        b((a, -944, 352), (c, 1056, RIDGE), ZINC)
    for a, c in ((-944, -687), (-473, -294), (-69, 64), (284, 522), (792, 1056)):
        b((-96, a, 352), (96, c, RIDGE), sides(IRON, bottom=TIMBER))
    for a, c in ((-687, -473), (-294, -69), (64, 284), (522, 792)):
        b((-96, a, RIDGE-12), (96, c, RIDGE), SKY)
        m.trim((-96, a, 353), (96, c, 355), sides(bottom=GLASS))
        for x in (-64, -32, 0, 32, 64):
            m.trim((x-1, a, 349), (x+1, c, 353), STEEL)
        for i in range(6):
            y = round(a + i*(c-a)/5)
            m.trim((-97, y-2, 344), (97, y+2, 350), IRON)
        m.finish()
    # Wicket centre and sill coincide with the eastern shutter outside.
    portal(m, "dispatch", "dispatch", "south", label="quayexit", narrow=True, distance=97)
    platform(m, "dispatch", "mail", 270)
    m.entity("info_player_start", (254, 915, 6), angles="0 270 0")


def roof(m):
    """Riveted Fink trusses, unloaded trolley wire and clerestory vents."""
    t = m.trim
    for x in (-96, -1, 96):
        t((x-3, -944, 343), (x+3, 1056, 351), TRIM)
    for side in (-1, 1):
        for r in (194, 281, 350):
            h = 376-r/4
            t((side*r-5, -944, h-10), (side*r+5, 1056, h), IRON)
        a, b = sorted((side*338, side*360))
        t((a, -944, 269), (b, 1056, 283), TRIM)
    # Leave sight lines to the attic desk from the catwalk. The tie
    # above a visitor on that walk has 116 HU of clear height.
    stations = (-877, -628, -376, -127, 122, 371, 620, 869)
    for i, y in enumerate(stations):
        t((-352, y-6, 260), (352, y+6, 269), IRON)
        t((-356, y-9, 258), (356, y+9, 261), STEEL)
        t((-5, y-4, 265), (5, y+4, 347), TRIM)
        for s in (-1, 1):
            a, b = sorted((s*339, s*360))
            t((a, y-14, 0), (b, y+14, 269), BRICK)
            t((a-2, y-17, 249), (b+2, y+17, 262), CORNICE)
            m.girder("xz", (s*350, 273), (s*82, 340), y-6, y+6, 10, IRON)
            for x0, z0, x1, z1 in ((0, 269, 161, 321), (161, 268, 161, 321),
                                   (161, 266, 252, 297), (87, 294, 87, 341)):
                m.girder("xz", (s*x0, z0), (s*x1, z1), y-3, y+3, 5, STEEL)
            t((s*161-11, y-5, 260), (s*161+11, y+5, 277), TRIM)
        m.finish()
        if i >= 2:
            # The alternating stagger spreads wear on a pantograph. The
            # line now ends on porcelain at the partition over the winch.
            x = 8 if i % 2 else -8
            t((x-1, y-1, 220), (x+1, y+1, 260), IRON)
            for z in (241, 245, 249):
                t((x-4, y-4, z), (x+4, y+4, z+2), WHITE)
            next_wire = f"ds_wire{i+1}" if i+1 < len(stations) else ""
            m.entity("move_rope" if next_wire else "keyframe_rope", (x, y, 221),
                     targetname=f"ds_wire{i}", NextKey=next_wire, Slack=4, Type=0, Subdiv=3,
                     RopeMaterial="cable/cable", Width=1.4, TextureScale=1, Collide=0)
    m.finish()


def wicket(m):
    from facades import bay
    t = m.trim
    for x in (-254, 0, 254):
        t((x-102, 1048, 0), (x+102, 1056, 160), sides(IRON, south=fit("metal/metaldoor032a")))
        t((x-109, 1033, 160), (x+109, 1056, 179), TRIM)
        t((x-102, 1052, 199), (x+102, 1056, 285), sides(IRON, south=bay("011c", nx=2)))
        t((x-107, 1042, 193), (x+107, 1056, 200), BASE)
        for dx in (-108, 108):
            t((x+dx-5, 1038, 0), (x+dx+5, 1056, 162), STEEL)
        for z in (32, 94, 141):
            if x == 254:
                for a, c in ((x-97, x-40), (x+40, x+97)):
                    t((a, 1042, z), (c, 1048, z+3), PATINA)
            else:
                t((x-97, 1042, z), (x+97, 1048, z+3), PATINA)
    for x in (-127, 127):
        t((x-11, 1034, 0), (x+11, 1056, 276), BRICK)
        t((x-15, 1031, 0), (x+15, 1057, 46), CONC)
    t((216, 1042, 0), (292, 1048, 133), STEEL)
    for x in (0, -254):
        for u in (x-31, x+31):
            t((u-4, 274, 0), (u+4, 1048, 1), IRON)
            t((u-2, 274, 1), (u+2, 1048, 2), STEEL)
    enamel(m, "mailband", (0, 1030, 136), "south", 132, 30, thickness=13)
    m.prop(CITY+"light_cagelight01_on", (123, 1029, 134), 270, solid=0)
    m.lamp((118, 980, 118), WARM, 124, 258)
    m.finish()


def trench(m):
    """The inspection walk slips beneath the two sorting rooms.

    Sunlight at the broken decking and red safety cages mark the flight
    at each end. A crouch is not required, even under the cross gate.
    """
    from pump import main
    t = m.trim
    stairs(m, "y", 96, 252, -26, 26, PIT, 0, 12, CHECKER, square_ends=True)
    stairs(m, "y", -700, -856, -26, 26, PIT, 0, 12, CHECKER, square_ends=True)
    for s in (-1, 1):
        u = s*31
        # The flanges stand a unit proud of the screed, including at
        # both stair landings. The narrower rail bears on the flange.
        t((u-2, -856, 1), (u+2, 252, 2), STEEL)
        t((u-4, -856, -6), (u+4, 252, 1), IRON)
        v = 42*s
        for a, c in ((172, 252), (-130, -21), (-337, -257), (-657, -565), (-856, -748)):
            t((v-5, a, 0), (v+5, c, 1), YELLOW, 8)
        for a, c in ((-352, -220), (-100, 233), (-829, -543)):
            rail(m, "y", a, c, v, 0, posts=4 if c-a > 200 else 2, wood=False)
            t((v-2, a, 0), (v+2, c, 6), TRIM)
    # Two removable decks let laden carts cross the inspection road.
    # The beams are above head height on the lower route.
    for a, c in ((-220, -100), (-543, -423)):
        t((-35, a, -4), (35, c, 2.5), GRATE)
        for y in (a+2, c-2):
            t((-38, y-2, -8), (38, y+2, .5), TRIM)
    m.finish()
    main(m, "y", -698, 94, -25, -57, 3,
         collars=(-677, -568, -423, -347, -222, -53, 62))
    main(m, "y", -695, 86, 25, -38, 2, ZINC,
         collars=(-672, -558, -429, -347, -207, -70, 60))
    m.entity("func_brush", children=m.detail, solidity=1)
    m.detail = []
    for y in (-637, -394, -117):
        m.prop(CITY+"light_cagelight02_on", (29, y, -65), 180, solid=0)
        m.lamp((12, y, -54), WARM, 27, 156)
    for y in (-560, -259, 40):
        m.entity("infodecal", (28, y, -43), texture="decals/decalconcretedrain002a")
    m.finish()


def loading(m):
    """Hand trolley ramp along the west loading bank, steps to the scales."""
    b, t = m.structural, m.trim
    b((-360, -351, 0), (-178, 785, 32), sides(BASE, top=Surface(SLABS, .27, .27)))
    m.detail.append(m.prism("yz", [(785, 0), (980, 0), (980, 2), (785, 32)],
                            -334, -191, GRANITE))
    for a, c in ((-347, -224), (-119, 339), (487, 769)):
        t((-181, a, 22), (-175, c, 33), STEEL)
        for y in range(a+39, c-20, 116):
            t((-177, y-7, 3), (-169, y+7, 33), TIMBER)
    for y in (-176, 418):
        stairs(m, "x", -126, -178, y-46, y+46, 0, 32, 4, CHECKER, square_ends=True)
    # The tally clerk can see the tagged cart through the high window.
    # Keep the right half of the ramp clear for the player with a parcel.
    m.prop(JUNK+"pushcart01a", (-244, 612, 66), 91, kind="dynamic_override")
    m.prop(JUNK+"cardboard_box002a", (-246, 618, 62), -2, kind="dynamic_override")
    for x, y, yaw in ((-297, 493, 4), (-298, 410, 0)):
        m.prop(JUNK+"wood_pallet001a", (x, y, 37), yaw, kind="dynamic_override")
    for x, y, z, yaw, kind in ((-302, 403, 61, 90, "001"), (-315, 492, 53, 6, "002"),
                               (-281, 492, 53, -5, "001"), (-300, 497, 77, 7, "002")):
        m.prop(JUNK+f"cardboard_box{kind}a", (x, y, z), yaw, kind="dynamic_override")
    m.finish()


def gate(m):
    """The partition is younger than both the stair and the rails.

    A mesh fanlight directly over the opening reveals the return sacks.
    The archive stays visible two storeys above the inspection trench.
    A lever on the inside releases both gates for a short walk back.
    """
    b, t = m.structural, m.trim
    b((-360, -406, 0), (112, -368, 132), CMU)
    b((222, -406, 0), (360, -368, 132), CMU)
    b((112, -406, 105), (222, -368, 132), sides(BASE, bottom=STEEL))
    t((-360, -368, 0), (112, -362, 41), BASE)
    for x in (-270, -166, -62, 42):
        t((x-41, -368, 54), (x+41, -366, 111), sides(STEEL, north=fit("metal/metaldoor032a")))
        t((x-44, -367, 51), (x+44, -348, 55), TRIM)
    for x in (109, 225):
        t((x-4, -409, 0), (x+4, -360, 127), STEEL)
        t((x-7, -411, 0), (x+7, -357, 22), IRON)
    for z in (1, 102):
        t((3, -410, z), (228, -406, z+3), TRIM)
    enamel(m, "staff", (167, -358, 119), "north", 91, 21, thickness=12)
    # The upper gate follows the landing at the east wall.
    for x in (213, 328):
        t((x-5, -396, LOFT), (x+5, -383, 259), PATINA)
    t((107, -396, 248), (337, -383, 258), TRIM)
    t((329, -394, LOFT), (359, -388, 249), MESH)
    for a, c in ((-360, -257), (-257, -152), (-152, -47), (-47, 58), (58, 210)):
        t((a, -384, LOFT), (c, -374, 188), PATINA)
        t((a, -381, 188), (c, -377, 249), MESH)
        t((c-4, -389, LOFT), (c+4, -371, 251), STEEL)
    for h in (184, 245):
        t((-360, -387, h), (213, -373, h+5), STEEL)
    for x, y, z, name in ((167, -415, 0, "ds_gate"), (270, -400, LOFT, "ds_grille")):
        parts = []
        for side in (-1, 1):
            u = x+side*50
            parts.append(m.brush((u-4, y-3, z+2), (u+4, y+3, z+102), STEEL))
        for bottom, top in ((2, 41), (96, 102)):
            parts.append(m.brush((x-47, y-3, z+bottom), (x+47, y+3, z+top), NAVY))
        parts.append(m.brush((x-47, y-1, z+41), (x+47, y+1, z+96),
                             sides(north=MESH, south=MESH)))
        m.entity("func_door", (x, y, z+51), targetname=name, children=parts,
                 movedir="0 180 0", lip=-7, speed=93, wait=-1, dmg=0,
                 spawnflags=0, noise1="Doors.Move6", noise2="Doors.FullOpen6")
    m.entity("logic_relay", (250, -465, 96), targetname="ds_release",
             events=[out("OnTrigger", "ds_gate", "Open"),
                     out("OnTrigger", "ds_grille", "Open", delay=.15)])
    t((230, -418, 36), (259, -406, 76), IRON)
    m.entity("func_button", (245, -421, 58), targetname="ds_exit", wait=.65, sounds=3,
             spawnflags=1025, children=[m.brush((237, -426, 46), (253, -417, 68), YELLOW, 8)],
             events=[out("OnPressed", "ds_release", "Trigger")])
    enamel(m, "exit", (246, -415, 91), "south", 54, 15, thickness=10)
    for x in (175, -120):
        t((x-11, -382, 121), (x+11, -321, 126), STEEL)
        m.prop(CITY+"light_domelight02_on", (x, -335, 121), solid=0)
        m.lamp((x, -311, 92), WARM, 93, 213)
    m.finish()


def galleries(m):
    """The east stair serves the sorting floor. The other is staff-only."""
    b, t = m.structural, m.trim
    # Stone deck over the cross passage, thinner steel service bridge.
    b((-360, -586, 126), (360, -406, LOFT), sides(BASE, top=CHECKER, bottom=CEILING))
    b((-360, -406, 132), (360, -368, LOFT), sides(BASE, top=CHECKER))
    b((206, -368, 130), (360, -72, LOFT), sides(IRON, top=CHECKER))
    b((48, -944, 127), (360, -586, LOFT), sides(IRON, top=TIMBER, bottom=CEILING))
    # The rear flight sits on cross bars with an expansion gap on
    # either side of the grating. Avoid grazing cuts along its edge.
    for i in (1, 5, 10, 15):
        y = -802 + 12*i
        t((-339, y-2, i*8-9), (-239, y+2, i*8-4), STEEL)
    stairs(m, "y", -802, -586, -334, -244, 0, LOFT, 18,
           CHECKER, handrail=-237, outer=3)
    stairs(m, "y", 162, -72, 228, 331, 0, LOFT, 18,
           CHECKER, handrail=222, outer=2)
    rail(m, "y", -367, -75, 210, LOFT, posts=4, wood=False)
    rail(m, "x", -237, 47, -582, LOFT, posts=4)
    t((205, -367, LOFT), (211, -74, LOFT+7), TRIM)
    for y in (-586, -370):
        t((-360, y-4, 118), (360, y+4, 128), TRIM)
    # Inset the posts from the edge of the loft. A hand truck must
    # be able to turn at the foot of the pit without clipping a plinth.
    t((81, -944, 118), (99, -568, 127), TRIM)
    t((80, -940, 115), (100, -568, 119), STEEL)
    for x, y in ((90, -571), (90, -807), (214, -91)):
        t((x-6, y-7, 0), (x+6, y+7, 128), IRON)
        t((x-12, y-12, 0), (x+12, y+12, 33), BASE)
        t((x-10, y-10, 111), (x+10, y+10, 131), STEEL)
    # The under-stair bay isn't the route up. The light falls on the
    # open side of the stair, drawing the eye past the screened recess.
    for x in (-336, -248):
        t((x-3, -590, 0), (x+3, -582, 120), STEEL)
    for h in (2, 36, 107):
        t((-337, -590, h), (-245, -583, h+5), IRON)
    t((-335, -588, 4), (-247, -585, 39), PATINA)
    t((-335, -588, 39), (-247, -585, 108), MESH)
    t((-331, -592, 110), (-249, -579, 118), TRIM)
    m.prop(CITY+"light_cagelight02_on", (-357, -483, 84), 0, solid=0)
    m.lamp((-305, -494, 80), NEUTRAL, 78, 199)
    enamel(m, "records", (279, -378, 238), "north", 112, 21, thickness=16)
    # Loaned glazing in the upstairs office. Preserve a view from the
    # archive desk down to the service chute on the floor below.
    for a, c in ((-944, -879), (-768, -745), (-635, -584)):
        b((48, a, LOFT), (62, c, 264), PAINT)
    for a, c in ((-879, -768), (-745, -635)):
        b((48, a, LOFT), (62, c, 182), PAINT)
        b((48, a, 243), (62, c, 264), PAINT)
        t((43, a-4, 179), (69, c+4, 184), TIMBER)
        pane = Surface(GLASS, .18, .18)
        t((53, a, 184), (55, c, 243), sides(west=pane, east=pane))
        for y in (a+2, (a+c)/2, c-2):
            t((50, y-2, 184), (58, y+2, 243), STEEL)
        t((52, a, 221), (57, c, 223), STEEL)
    b((62, -601, LOFT), (181, -586, 264), PAINT)
    b((279, -601, LOFT), (360, -586, 264), PAINT)
    b((181, -601, 245), (279, -586, 264), PAINT)
    b((48, -944, 264), (360, -586, 274), sides(IRON, bottom=CEILING))
    for x in (180, 280):
        t((x-4, -605, LOFT), (x+4, -581, 249), TIMBER)
    t((176, -605, 243), (284, -581, 251), TIMBER)
    for y in (-666, -834):
        t((59, y-4, 257), (360, y+4, 264), TIMBER)
    t((52, -587, 247), (164, -582, 259), NAVY)
    enamel(m, "records", (110, -577, 217), "north", 102, 24, thickness=10)
    m.finish()


def booth(m):
    """Open counter to the north, unlocked staff passage to the west."""
    b, t = m.structural, m.trim
    b((164, 260, 0), (360, 276, 133), PAINT)
    b((164, 276, 0), (176, 340, 133), PAINT)
    b((164, 340, 107), (176, 419, 133), PAINT)
    b((164, 419, 0), (176, 503, 133), PAINT)
    b((176, 487, 0), (360, 503, 37), PATINA)
    b((176, 487, 95), (360, 503, 133), PATINA)
    b((157, 253, 133), (360, 515, 144), sides(NAVY, bottom=CEILING))
    t((155, 251, 137), (160, 517, 146), STEEL)
    for x in (181, 324):
        t((x-6, 482, 34), (x+6, 507, 100), NAVY)
    for x in (187, 318):
        t((x-2, 492, 37), (x+2, 505, 95), TIMBER)
    for y in (340, 419):
        t((158, y-3, 0), (180, y+3, 112), TIMBER)
    t((157, 334, 104), (181, 426, 113), TIMBER)
    t((325, 493, 36), (360, 498, 96), GRATE)
    t((162, 471, 37), (358, 517, 41), TIMBER, 8)
    t((162, 513, 33), (358, 517, 38), NAVY)
    enamel(m, "returns", (250, 507, 115), "north", 117, 26, thickness=5)
    enamel(m, "mailband", (157, 303, 76), "west", 54, 14, thickness=8)
    # Repeat the departure time above the return hatch, in the line
    # of sight from the pedestrian entrance.
    t((203, 482, 142), (302, 504, 189), NAVY)
    enamel(m, "collection", (252, 508, 166), "north", 94, 24, thickness=5)
    m.prop(LAB+"desklamp01", (305, 483, 50), 151, kind="dynamic_override", solid=0)
    m.lamp((295, 501, 65), WARM, 37, 123)
    m.prop(CITY+"paper01", (197, 500, 43), 17, kind="dynamic_override", solid=0)
    m.prop(CITY+"light_domelight02_on", (253, 379, 133), solid=0)
    m.lamp((245, 382, 94), WARM, 88, 206)
    m.prop("props_interiors/radiator01a", (233, 284, 20), 90, kind="dynamic_override")
    m.prop(LAB+"lockers", (340, 311, 0), 180)
    m.prop(CITY+"chair_office01a", (304, 386, 1), 116, kind="dynamic_override")
    m.finish()


def records(m):
    """A transferred address can be picked up at the ledger desk."""
    t = m.trim
    for y in (-767, -715, -665):
        m.prop("props_interiors/furniture_cabinetdrawer02a", (323, y, LOFT+39),
               180, kind="dynamic_override")
    for j, cover in enumerate(("blue", "bluelabel", "greenlabel", "graylabel01a", "redlabel")):
        m.prop(LAB+"binder"+cover, (323, -688+4*j, LOFT+78),
               180, kind="dynamic_override", solid=0)
    m.prop(CITY+"shelfunit01a", (148, -919, LOFT), 180, kind="dynamic_override")
    for model, pos, yaw in (("binderredlabel", (131, -918, 167), 90),
                            ("bindergreen", (135, -918, 167), 90),
                            ("box01a", (162, -918, 191), -1),
                            ("box01b", (164, -918, 206), -11)):
        m.prop(LAB+model, pos, yaw, kind="dynamic_override", solid=0)
    m.prop("props_interiors/furniture_desk01a", (176, -765, LOFT+20), 90, kind="dynamic_override")
    m.prop(CITY+"chair_office01a", (173, -823, LOFT), 67, kind="dynamic_override")
    m.prop(LAB+"desklamp01", (201, -766, LOFT+49), 173, solid=0, kind="dynamic_override")
    m.lamp((192, -763, LOFT+60), WARM, 34, 127)
    m.prop(LAB+"binderbluelabel", (155, -769, LOFT+41.5), angles=(0, -7, 90),
           kind="physics", spawnflags=1)
    m.prop(CITY+"light_domelight02_on", (235, -713, 264), solid=0)
    m.lamp((230, -702, 222), NEUTRAL, 88, 210)
    for x in (70, 347):
        t((x-4, -942, LOFT), (x+4, -601, LOFT+8), TIMBER)
    t((192, -944, 173), (296, -941, 238), TIMBER)
    m.entity("infodecal", (250, -940, 204), texture="decals/decal_posters003a")
    m.finish()


def sorting(m):
    """Bins are grouped by round. The final rack has been cleared."""
    from pump import main
    t = m.trim
    # Letter cases left in the public half, awaiting the morning run.
    for y in (-57, -184):
        for z in (68, 89, 110, 131):
            t((-354, y-52, z), (-328, y+52, z+2), TIMBER)
        for u in (-51, -26, 0, 26, 51):
            t((-354, y+u-1, 69), (-331, y+u+1, 131), TIMBER)
        t((-359, y-51, 41), (-353, y+51, 132), NAVY)
        t((-352, y-53, 65), (-310, y+53, 69), TIMBER)
        for u in (-48, 48):
            t((-351, y+u-2, 32), (-316, y+u+2, 66), PATINA)
    for y, z, yaw in ((-193, 69, 14), (-43, 91, 0), (-88, 70, -7), (-170, 112, 0)):
        m.prop(CITY+"paper01", (-337, y, z+2), yaw, kind="dynamic_override", solid=0)
    m.prop(JUNK+"garbage_newspaper001a", (-315, -148, 71), -4, kind="physics", spawnflags=1)
    m.prop(CITY+"chair_office01a", (-271, -92, 32), 215, kind="dynamic_override")
    # A rail-mounted bag cradle over the cancelled mail. A superintendent
    # can see it through the wired window in the upstairs archive.
    for x in (-152, -47):
        t((x-5, -942, 215), (x+5, -586, 231), IRON)
        t((x-8, -942, 215), (x+8, -586, 218), TRIM)
        for y in (-845, -673):
            t((x-2, y-2, 231), (x+2, y+2, 324), STEEL)
    for y in (-743, -712):
        t((-168, y-4, 202), (-35, y+4, 216), YELLOW)
    t((-117, -753, 192), (-78, -704, 209), PATINA)
    m.prop(CITY+"pulleyhook01", (-99, -726, 69), 90, solid=0)
    m.prop("props_wasteland/laundry_basket001", (-99, -727, 23), 8, kind="dynamic_override")
    m.prop("props_wasteland/laundry_basket001", (-114, -810, 23), -17, kind="dynamic_override")
    # Keep a clear strip between the suspended cradle and the rail.
    # The side wall catches reflected light from above the stair.
    for y in (-884, -617):
        t((-233, y, 0), (-157, y+5, .7), YELLOW, 8)
    enamel(m, "records", (-353, -874, 96), "east", 96, 18, thickness=5)
    m.prop(CITY+"light_cagelight01_on", (-281, -941, 119), 90, solid=0)
    m.lamp((-266, -885, 99), WARM, 91, 196)
    enamel(m, "mailband", (-132, -934, 106), "north", 128, 29, thickness=11)
    main(m, "x", -351, 44, -914, 178, 8, ZINC, collars=(-254, -70))
    # Ration post is sealed in crates before it goes back on the van.
    m.prop(JUNK+"wood_pallet001a", (277, -812, 5), 4, kind="dynamic_override")
    m.prop(JUNK+"wood_crate002a", (274, -811, 29), 4, kind="dynamic_override")
    m.prop(JUNK+"wood_crate001a", (277, -820, 69), 4, kind="physics", spawnflags=1)
    m.prop(CITY+"suitcase001a", (277, -883, 10), 17, kind="physics", spawnflags=1)
    m.prop(CITY+"light_cagelight02_on", (171, -941, 97), 90, solid=0)
    m.lamp((192, -830, 74), WARM, 107, 264)
    m.finish()


def lights(m):
    m.entity("light_environment", (97, 28, 166), angles="0 142 0", pitch=-47,
             _light="255 226 181 552", _ambient="170 196 231 137", _lightHDR="-1 -1 -1 1",
             _ambientHDR="-1 -1 -1 1", _lightscaleHDR=1, _AmbientScaleHDR=1, SunSpreadAngle=3)
    m.entity("env_tonemap_controller", (103, 44, 116), targetname="city_tone")
    m.entity("env_soundscape", (100, 492, 73), radius=2200, soundscape="d1_canals_pipe_chamber")
    for pt in ((184, 736, 83), (-194, 253, 91), (118, -153, 84),
               (0, -160, -43), (-138, -644, 99), (217, -724, 213)):
        m.entity("env_cubemap", pt, cubemapsize=0)
    for x, y, z, tint in ((-155, 740, 193, PUBLIC), (202, 629, 194, NEUTRAL),
                          (-244, 195, 191, NEUTRAL), (117, 81, 207, PUBLIC),
                          (-119, -236, 181, WARM), (-256, -681, 203, NEUTRAL)):
        m.trim((x-2, y-2, z+1), (x+2, y+2, 372-abs(x)*.25), IRON)
        m.prop(CITY+"light_industrialbell01_on", (x, y, z), solid=0)
        m.lamp((x, y, z-41), tint, 259, 390)
    m.prop(CITY+"light_cagelight01_on", (176, -586, 91), 270, solid=0)
    m.lamp((176, -603, 76), WARM, 112, 234)
    m.lamp((221, -485, 212), NEUTRAL, 116, 229)
    m.lamp((-253, -485, 211), WARM, 128, 260)
    m.finish()


def morning_clock(m):
    """The public can read the dial from the towpath door and the pit."""
    x, y, h = -94, 371, 192
    t = m.trim
    for u in (-25, 25):
        t((x+u-2, y-3, h+39), (x+u+2, y+3, 260), IRON)
        t((x+u-4, y-4, 245), (x+u+4, y+4, 258), TRIM)
    t((x-43, y-7, h-43), (x+43, y+7, h+43), NAVY)
    plate = fit("city27/rail/shed_clock", 512, 512)
    for side, face, yaw in ((1, "north", 0), (-1, "south", 180)):
        name = "ds_dial_" + face
        a, b = sorted((y+side*7, y+side*8))
        t((x-41, a, h-41), (x+41, b, h+41), sides(IRON, **{face: plate}), 8)
        for key, reach, half, layer in (("_h", 21, 2.4, 9), ("_m", 33, 1.4, 11)):
            v = y+side*layer
            m.entity("func_brush", (x, v, h), targetname=name+key, solidity=1,
                     disableshadows=1, disableshadowdepth=1,
                     children=[m.brush((x-half, v-.7, h-4), (x+half, v+.7, h+reach), IRON, 4)])
        m.entity("rpm_wall_clock", (x, y+side*17, h), targetname=name, dial_yaw=yaw,
                 hour_hand=name+"_h", minute_hand=name+"_m")
    m.finish()


def letterbox(m):
    # A sorting slot backed onto a locked door. E can also be used on
    # the plate above the opening. The story supplies the filing prompt.
    t = m.trim
    scarlet = "brick/brickwall032a"
    t((136, 277, 16), (165, 327, 69), IRON)
    t((133, 274, 67), (165, 330, 72), STEEL)
    t((134, 277, 12), (162, 327, 17), TRIM)
    parts = [m.brush((132, 278, 18), (137, 326, 66), scarlet, 8),
             m.brush((129, 281, 50), (132, 323, 58), IRON, 4),
             m.brush((128, 280, 57), (133, 324, 59), STEEL, 4),
             m.brush((130, 281, 30), (132, 323, 42),
                     sides(IRON, west=fit("city27/rail/returns_box", 512, 128)), 4)]
    m.entity("func_button", (133, 302, 47), targetname="ds_box", spawnflags=1025,
             wait=1, sounds=3, children=parts)
    m.prop(CITY+"light_cagelight01_on", (158, 304, 104), 180, solid=0)
    m.lamp((127, 305, 85), WARM, 59, 153)
    m.finish()


def shed_walls(m):
    """Whitewash up to shoulder height, high grilles in the old bays.

    The flank against the housing block lost its windows. A conduit
    and the gas riser follow the old openings above the loading bank.
    """
    from pump import main
    t = m.trim
    # Land the change in height at the masonry pier above the bank.
    for s, side, ends in ((1, "west", (-362, -127, 122, 256, 511, 620, 869, 1056)),
                          (-1, "east", (-944, -877, -628, -376, -127, 122, 371, 620, 869, 1056))):
        def band(a, b, y0, y1, z0, z1, mat):
            x0, x1 = sorted((s*(360-a), s*(360-b)))
            t((x0, y0, z0), (x1, y1, z1), mat)
        for a, c in zip(ends, ends[1:]):
            if s == 1 and a == 256:
                continue
            z = 32 if s == -1 and -376 <= a < 620 else 0
            face = sides(BASE, **{side: fit("plaster/plasterwall022c", repeats=2 if c-a>180 else 1)})
            band(0, 3, a, c, z, z+124, face)
            band(2, 6, a, c, z, z+11, BASE)
            band(0, 6, a, c, z+123, z+128, TIMBER)
        for mid in ((-6, 507, 745) if s==1 else (-244, 250, 743)):
            face = sides(SOOT, **{side: fit("brick/brickwall034b", repeats=2)})
            band(0, 4, mid-93, mid+93, 169, 257, face)
            band(0, 13, mid-92, mid+92, 166, 172, CORNICE)
            band(0, 10, mid-92, mid+92, 255, 259, TRIM)
        m.finish()
    main(m, "y", -358, 1054, -331, 154, 3, PATINA,
         collars=(-279, -57, 202, 452, 695, 952))
    main(m, "y", 296, 1050, 332, 147, 4, ZINC, collars=(377, 587, 764, 966))
    # The station round waits by the public wicket. The discarded
    # paperwork and notices are confined to the waiting area.
    m.prop(CITY+"bench01a", (336, 750, 20), 180, kind="dynamic_override")
    m.prop(JUNK+"trashbin01a", (331, 684, 20), 193, kind="dynamic_override")
    m.prop(JUNK+"garbage_newspaper001a", (330, 735, 22), -26, solid=0, kind="dynamic_override")
    m.prop(CITY+"gasmeterpipes001a", (-350, 221, 92), 0, solid=0)
    m.prop(CITY+"lockers001a", (-344, 315, 68), kind="dynamic_override")
    t((350, 684, 53), (357, 811, 118), TIMBER)
    for y, z, decal in ((757, 87, "decal_posters003a"), (955, 64, "decal_posters001a")):
        m.entity("infodecal", (349 if z > 80 else 356, y, z), texture="decals/"+decal)
    m.finish()


def routes(m):
    # One connected route via the trench even before the crew opens the gates.
    for x in (-90, 104):
        for y in (900, 735, 590, 475, 370, 240, 110, -29, -162, -310):
            m.node(x, y, 6)
    for x, y in ((263, 934), (249, 747), (246, 553), (208, 384), (263, 446),
                 (98, 294), (269, 222), (173, -297), (-264, 998)):
        m.node(x, y, 6)
    for y in (882, 792, 647, 462, 301, 119, -45, -180, -281):
        m.node(-208 if y < 882 else -249, y, 38 if y < 882 else 22)
    for x, y in ((-116, -495), (-175, -614), (-182, -770), (-262, -890),
                 (-155, -887), (17, -899), (172, -842), (149, -687), (165, -509), (304, -532)):
        m.node(x, y, 6)
    for x, y in ((-281, -525), (-165, -484), (-39, -481), (101, -480), (257, -517),
                 (220, -660), (292, -792), (239, -879), (108, -837), (99, -702)):
        m.node(x, y, LOFT+6)
    for y in (-299, -180, -93):
        m.node(279, y, LOFT+6)
    for x, y, h in ((279, 160, 14), (279, 56, 78), (279, -53, 142),
                    (-281, -798, 14), (-281, -696, 78), (-281, -604, 142)):
        m.node(x, y, h)
    for y in (-655, -505, -351, -204, -63, 80):
        m.node(0, y, PIT+6)


def dispatch():
    from postvan import mail_van
    m = District("sky_day01_04")
    shell(m)
    roof(m)
    wicket(m)
    mail_van(m, "ds", 0, 606, 1, parked=False)
    trench(m)
    loading(m)
    gate(m)
    galleries(m)
    booth(m)
    records(m)
    sorting(m)
    lights(m)
    shed_walls(m)
    letterbox(m)
    morning_clock(m)
    routes(m)
    return m
