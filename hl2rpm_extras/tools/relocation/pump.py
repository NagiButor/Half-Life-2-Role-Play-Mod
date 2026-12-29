"""Canal Nine waterworks. The visitor and shift mechanic use separate doors.

Visitors enter at street level, see both machines and can find the shift
office without going down onto the floor. The intake door under the quay
opens onto the south service aisle. Two stairs let a worker reach the
isolators and the gauges by a different route.
"""
from __future__ import annotations

from architecture import District, CLIP, ND, SKY, Surface, fit, sides, out
from civic import enamel, rail, stairs
from doorways import portal
from railway import BASE, BRICK, CEILING, CONC, GRANITE, IRON, NAVY, NEUTRAL, PLASTER
from railway import PUBLIC, SLABS, STEEL, TIMBER, TRIM, WARM, WHITE, ZINC

LOW, DECK, HIGH = -128, 0, 352
BRICKWORK = "brick/brickwall031a"
DARK = "brick/brickwall014a"
TREAD = "metal/metalfloor007a"
GRATE = "metal/metalgrate013a"
WIRE = "metal/metalfence007a"
YELLOW = "metal/metalwall004a"
SEAL = "metal/metalwall032a"
WASH = "plaster/plasterwall017a"
TILE = "tile/tilefloor008a"
SCREED = "concrete/concretefloor011a"
CITY, PIPE = "props_c17/", "props_pipes/"
LAB, WASTE = "props_lab/", "props_wasteland/"


def masonry(m):
    b = m.structural
    # West strip and the notch around the south stair. Keep the outer
    # brush hull tight around the stairs so the intake never sees sky.
    b((-312, -548, -162), (48, 464, 0), sides(BASE, top=SLABS))
    b((48, -548, -162), (272, -368, 0), sides(BASE, top=SLABS))
    b((48, -228, -162), (272, 464, 0), sides(BASE, top=SLABS))
    b((48, -368, -162), (272, -228, LOW), sides(top=SCREED))
    b((272, -548, -162), (864, 464, LOW), sides(top=SCREED))
    b((-312, -548, 0), (272, -522, 198), DARK)
    b((-312, -548, 198), (180, -522, 225), DARK)
    b((180, -548, 198), (272, -522, HIGH), BRICKWORK)
    b((-312, -522, 0), (-288, 30, 197), DARK)
    b((-312, 30, 158), (-288, 464, 197), DARK)
    b((-312, 440, 0), (180, 464, 200), BRICKWORK)
    b((-312, -522, 197), (180, 464, 225), sides(BRICKWORK, bottom=CEILING))
    b((180, -522, 197), (204, 440, HIGH), BRICKWORK)
    for x0, x1 in ((272, 458), (616, 864)):
        b((x0, -548, LOW), (x1, -522, HIGH), BRICKWORK)
    b((458, -548, -18), (616, -522, HIGH), BRICKWORK)
    b((840, -522, LOW), (864, 464, HIGH), DARK)
    b((180, 440, 0), (272, 464, HIGH), BRICKWORK)
    b((272, 440, LOW), (840, 464, HIGH), BRICKWORK)
    b((180, -548, HIGH), (312, 464, HIGH+24), sides(DARK, bottom=CONC))
    b((708, -548, HIGH), (864, 464, HIGH+24), sides(DARK, bottom=CONC))
    for a, c in ((-548, -322), (248, 464)):
        b((312, a, HIGH), (708, c, HIGH+24), sides(DARK, bottom=CONC))
    b((312, -322, HIGH), (708, 248, HIGH+24), SKY)
    # Full masonry on three sides of the foreman's booth. Its clerks
    # can see a visitor on the approach through the low internal windows.
    b((-568, 30, -31), (-312, 464, 0), sides(top=TIMBER))
    b((-568, 30, 0), (-544, 464, 184), WASH)
    b((-544, 30, 0), (-312, 54, 184), PLASTER)
    b((-544, 440, 0), (-312, 464, 184), PLASTER)
    b((-544, 54, 158), (-312, 440, 184), sides(bottom=CEILING))
    for y0, y1 in ((30, 54), (135, 158), (252, 275), (416, 440)):
        b((-312, y0, 0), (-288, y1, 158), WASH)
    for y0, y1 in ((54, 135), (275, 416)):
        b((-312, y0, 0), (-288, y1, 43), WASH)
        b((-312, y0, 118), (-288, y1, 158), WASH)
    b((-312, 158, 112), (-288, 252, 158), WASH)
    # Drain walk under the front street, one storey down.
    b((438, -736, -162), (636, -548, LOW), sides(top=TILE))
    b((438, -736, LOW), (636, -714, -18), CONC)
    b((438, -714, LOW), (458, -548, -18), CONC)
    b((616, -714, LOW), (636, -548, -18), CONC)
    b((438, -736, -18), (636, -548, 4), sides(bottom=BASE))
    portal(m, "pump", "motor", "north", label="towpath", distance=104)
    portal(m, "pump", "grille", "north", narrow=True, distance=102)
    enamel(m, "towpath", (537, -516, 7), "north", 112, 24, thickness=20)
    m.entity("info_player_start", (0, -408, 6), angles="0 90 0")


def stairs_and_galleries(m):
    t = m.trim
    # Height of both flights matches the door-to-door rise on the quay.
    # The southern flight reverses in a notch under the west wall.
    stairs(m, "x", 272, 48, -346, -249, LOW, 0, 16, decking=TREAD,
           handrail=-243, outer=True)
    stairs(m, "x", 496, 272, 144, 240, LOW, 0, 16, decking=TREAD,
           handrail=138, outer=True)
    # No handrail across either landing. Thin safety mesh at ankle height.
    for y0, y1 in ((-510, -375), (-221, 123)):
        rail(m, "y", y0, y1, 266, 0, posts=4, wood=False)
        t((264, y0, 0), (268, y1, 7), STEEL)
    for y in (-375, -221):
        rail(m, "x", 266, 48, y, 0, posts=3, wood=False, shared_start=True)
        t((46, y-2, 0), (264, y+2, 7), STEEL)
    # A short bridge makes an inspection walk along the rear manifold.
    m.structural((272, 290, -16), (840, 440, 0), sides(IRON, top=TREAD))
    for x in (291, 526, 775):
        t((x-9, 281, LOW), (x+9, 299, -16), STEEL)
        t((x-14, 276, LOW), (x+14, 304, LOW+25), BASE)
        t((x-18, 272, -31), (x+18, 308, -16), TRIM)
        m.girder("yz", (294, -68), (345, -16), x-5, x+5, 7, STEEL)
    t((272, 283, -15), (841, 290, 8), IRON)
    rail(m, "x", 275, 811, 286, 0, posts=7, wood=False)
    rail(m, "y", 258, 282, 266, 0, wood=False)
    # The paint marks survive at the step noses under grime.
    for x0, x1, y0, y1, z in ((35, 46, -349, -244, 0), (259, 270, 141, 243, 0),
                                (274, 281, -344, -251, LOW), (498, 506, 143, 240, LOW)):
        t((x0, y0, z), (x1, y1, z+1), YELLOW, 8)
    m.finish()


def truss(m):
    # A continuous overhead runway, trolley and hoisting hook above
    # the idle set. The diagonals clear the glass on both roof slopes.
    t = m.trim
    bays = (-464, -196, 67, 302)  # Keep the pedestal clear of the stair guard.
    for y in bays:
        for x in (218, 826):
            t((x-9, y-13, 0), (x+9, y+13, 342), STEEL)
            t((x-13, y-17, -1), (x+13, y+17, 37), BASE)
            if x > 500 and y < 290:
                t((x-9, y-13, LOW), (x+9, y+13, 0), STEEL)
                t((x-15, y-16, LOW), (x+15, y+16, LOW+25), BASE)
            t((x-16, y-17, 271), (x+16, y+17, 292), TRIM)
        t((205, y-6, 290), (837, y+6, 298), IRON)
        t((205, y-5, 339), (837, y+5, 348), IRON)
        for u in range(6):
            x = 220 + u*100
            m.girder("xz", (x, 294), (x+50, 343), y-3, y+3, 6, STEEL)
            m.girder("xz", (x+50, 343), (x+100, 294), y-3, y+3, 6, STEEL)
        m.finish()
    for x in (360, 743):
        t((x-8, -521, 269), (x+8, 440, 290), TRIM)
        t((x-12, -521, 266), (x+12, 440, 270), YELLOW)
        for y in (center-4 for center in bays):
            t((x-14, y-10, 267), (x+14, y+16, 296), STEEL)
    # Bridge crane parks over the forward bearing of set two.
    for y in (-119, -75):
        t((326, y-7, 234), (790, y+7, 251), YELLOW)
        t((321, y-10, 251), (795, y+10, 257), IRON)
    for x in (360, 743):
        t((x-11, -144, 246), (x+11, -50, 266), STEEL)
    t((653, -123, 225), (713, -71, 255), IRON)
    m.prop(CITY+"pulleyhook01", (685, -95, 86), 90, solid=0)
    # Wired glass monitor. A true sky portal behind the grid keeps
    # moving shadows aligned with the street outside.
    for x in range(312, 709, 44):
        t((x-2, -322, 348), (x+2, 248, 352), IRON)
    for y in range(-322, 249, 57):
        t((312, y-2, 345), (708, y+2, 348), STEEL)
    t((312, -322, 349), (708, 248, 351), sides(bottom="glass/glasswindow007a"))
    for y in (-325, 250):
        t((303, y-7, 343), (717, y+7, 352), TRIM)
    for x, y in ((379, -462), (719, -462), (389, 299), (682, 299)):
        t((x-1, y-1, 201), (x+1, y+1, 290), STEEL)
        m.prop(CITY+"light_industrialbell01_on", (x, y, 202), solid=0)
        m.lamp((x, y, 156), PUBLIC, 356, 464)
    m.finish()


def main(m, axis, start, end, u, h, radius, colour=STEEL, collars=()):
    """A flanged pipe. The matching cast iron collars hide the join
    where a run turns into the wall or drops into the valve trunk."""
    def section(r):
        s = r*.4
        return [(u+x, h+z) for x, z in
                ((r,s), (s,r), (-s,r), (-r,s), (-r,-s), (-s,-r), (s,-r), (r,-s))]
    plane = "yz" if axis == "x" else "xz"
    m.detail.append(m.prism(plane, section(radius), start, end, colour))
    for p in collars:
        m.detail.append(m.prism(plane, section(radius+4), p-3, p+3, IRON))


def machinery(m):
    t = m.trim
    for x in (418, 687):
        t((x-122, -200, LOW), (x+122, 64, LOW+16), BASE)
        t((x-111, -196, LOW+16), (x+111, 59, LOW+20), TRIM)
        # Two matching pump sets coupled to the axial motors. The mesh
        # has a rounded volute. Preserve the walking gap along the shaft.
        m.prop("props_canal/generator01", (x, -69, LOW+92))
        for side in (-1, 1):
            u = x+side*94
            for y in (-170, 42):
                t((u-7, y-7, LOW+19), (u+7, y+7, LOW+26), STEEL)
        main(m, "y", -231, -187, x, LOW+60, 18, ZINC, (-218, -197))
        t((x-18, -231, LOW), (x+18, -195, LOW+58), ZINC)
        t((x-22, -235, LOW+6), (x+22, -191, LOW+12), IRON)
    main(m, "x", 276, 840, 401, -78, 28, STEEL, (298, 452, 655, 819))
    main(m, "x", 276, 840, 401, -35, 10, ZINC, (321, 735))
    # Three inspection points on the low line. Keep the centre gangway
    # passable at the shaft and under the rear grating.
    for x in (379, 615, 748):
        m.prop(PIPE+"valve001", (x, 365, LOW+2), 90, solid=0)
    for x in (474, 793):
        m.prop(CITY+"light_domelight02_on", (x, 340, -16), solid=0)
        m.lamp((x, 355, -39), NEUTRAL, 61, 176)
    # Suction header beneath the street. Its right-hand branch is
    # leaking when the player arrives.
    for a, c in ((272, 456), (619, 840)):
        main(m, "x", a, c, -485, LOW+48, 21, STEEL, (a+22, c-22))
        t((a+26, -519, LOW), (a+42, -458, LOW+40), TRIM)
        t((c-44, -519, LOW), (c-28, -458, LOW+40), TRIM)
    t((450, -522, LOW), (461, -461, -18), STEEL)
    t((610, -522, LOW), (623, -461, -18), STEEL)
    t((450, -522, -18), (623, -452, -9), IRON)
    m.prop(CITY+"light_domelight02_on", (536, -611, -18), solid=0)
    m.lamp((536, -611, -40), WARM, 114, 196)
    m.prop(CITY+"light_cagelight02_on", (356, -522, -36), 90, solid=0)
    m.lamp((356, -467, -26), PUBLIC, 132, 266)
    m.finish()

    # A parented handwheel, with its usable surface on the same side
    # as the rim. A one-way spindle holds its angle after the repair.
    x, y, h = 716, -462, LOW+48
    t((x-15, y-14, h-13), (x+15, y+2, h+13), IRON)
    enamel(m, "bleed", (x, -515, h+45), "north", 96, 22, thickness=7)
    spindle = m.brush((x-3, y-3, h-3), (x+3, y+3, h+3), ZINC)
    m.entity("func_door_rotating", (x, y, h), targetname="pw_spindle",
             children=[spindle], speed=144, wait=-1, distance=155, dmg=0,
             spawnflags=8+16+32+128, noise1="Doors.Move8", noise2="Doors.FullOpen8")
    m.prop(PIPE+"valvewheel001", (x, y, h), angles=(90, 90, 0), kind="dynamic_override",
           parentname="pw_spindle", solid=0, name="pw_handle")
    m.entity("func_button", (x, y+17, h), targetname="pw_bleed", spawnflags=1025,
             wait=-1, sounds=0, children=[m.brush((x-17, y+12, h-16), (x+17, y+22, h+16),
                                                 "tools/toolsinvisible")],
             events=[out("OnPressed", "pw_spindle", "Open"),
                     out("OnPressed", "pw_leak", "TurnOff", delay=.69),
                     out("OnPressed", "pw_hiss", "StopSound", delay=.81)])
    m.entity("env_steam", (764, -458, -75), targetname="pw_leak", angles="-54 45 0",
             InitialState=1, Type=0, SpreadSpeed=8, Speed=105, StartSize=4,
             EndSize=18, JetLength=104, Rate=33, rendercolor="171 225 254", renderamt=171,
             RollSpeed=5)
    m.entity("ambient_generic", (777, -445, -76), targetname="pw_hiss",
             message="ambient/levels/canals/waterleak_loop1.wav", health=6,
             pitch=100, pitchstart=100, radius=526, spawnflags=0)
    m.prop(CITY+"light_cagelight01_on", (715, -522, -2), 90, solid=0)
    m.lamp((740, -453, -18), NEUTRAL, 143, 227)
    m.finish()


def switchboard(m):
    t = m.trim
    # All three handles can be reached from the gallery. The campaign
    # only latches one after the foreman has released the isolator.
    t((313, 394, 0), (829, 440, 13), BASE)
    t((320, 408, 13), (822, 440, 131), IRON)
    t((310, 401, 131), (832, 440, 141), TRIM)
    t((312, 400, 17), (831, 408, 23), STEEL)
    for x in (333, 493, 649, 806):
        t((x-5, 401, 22), (x+5, 409, 136), ZINC)
    for u, tag in ((410, "yard"), (572, "tie"), (728, "riser")):
        name = "pw_"+tag
        t((u-65, 405, 28), (u+65, 409, 120), STEEL)
        t((u-17, 400, 36), (u+17, 405, 85), IRON)
        enamel(m, tag, (u, 399, 100), "south", 85, 20, thickness=7)
        m.prop(LAB+"tpswitch", (u, 399, 61), -90, kind="dynamic", solid=0,
               name=name+"_handle", DefaultAnim="idle")
        m.entity("func_button", (u, 389, 61), targetname=name, spawnflags=1025,
                 wait=.6, sounds=1, children=[m.brush((u-20, 380, 38), (u+20, 399, 84),
                                                      "tools/toolsinvisible")])
        for x in (u-42, u+42):
            t((x-5, 399, 54), (x+5, 405, 71), NAVY)
            t((x-3, 396, 59), (x+3, 400, 66), ZINC)
            m.entity("env_sprite", (x, 394, 62), targetname=name+"_lamp", spawnflags=0,
                     model="sprites/light_glow01.vmt", rendercolor="123 231 135", scale=.13,
                     rendermode=5, renderamt=196, framerate=0)
        m.entity("logic_relay", (u, 367, 128), targetname=name+"_release",
                 events=[out("OnTrigger", name+"_handle", "SetAnimation", "switch"),
                         out("OnTrigger", name+"_lamp", "ShowSprite", delay=.37),
                         out("OnTrigger", "pw_run", "PlaySound", delay=.48)])
    m.entity("ambient_generic", (535, 98, 52), targetname="pw_run",
             message="ambient/levels/canals/generator_ambience_loop1.wav", health=7,
             pitch=100, pitchstart=100, radius=1100, spawnflags=16)
    for x in (404, 724):
        t((x-14, 381, 150), (x+14, 440, 156), STEEL)
        m.prop(CITY+"light_domelight02_on", (x, 395, 150), solid=0)
        m.lamp((x, 371, 122), WARM, 84, 216)
    main(m, "x", 257, 838, 405, 191, 13, STEEL, (347, 510, 706))
    for x in (386, 660, 800):
        t((x-3, 390, 138), (x+3, 397, 182), ZINC)
        t((x+9, 390, 138), (x+15, 397, 182), ZINC)
    m.finish()


def duty_room(m):
    t = m.trim
    for y0, y1 in ((54, 135), (275, 416)):
        t((-317, y0-6, 40), (-281, y1+6, 45), TIMBER)
        for y in (y0, (y0+y1)/2, y1):
            t((-304, y-2, 44), (-297, y+2, 119), NAVY)
        t((-303, y0, 93), (-298, y1, 96), NAVY)
        pane = Surface("glass/glasswindow007a", .16, .16)
        t((-301, y0, 44), (-299, y1, 118), sides(east=pane, west=pane))
    for y in (158, 252):
        t((-316, y-5, 0), (-283, y+5, 116), ZINC)
    t((-316, 153, 108), (-283, 257, 116), ZINC)
    enamel(m, "shift", (-282, 205, 133), "east", 99, 22, thickness=6)
    for y in (61, 431):
        t((-544, y-6, 139), (-312, y+6, 158), TIMBER)
    for x in (-534, -321):
        t((x-4, 54, 0), (x+5, 440, 8), TIMBER)
    m.prop("props_interiors/furniture_desk01a", (-427, 135, 20), 90, kind="dynamic_override")
    m.prop(CITY+"chair_office01a", (-431, 88, 0), 84, kind="dynamic_override")
    m.prop(LAB+"desklamp01", (-453, 129, 49), 6, solid=0, kind="dynamic_override")
    m.lamp((-445, 145, 59), WARM, 34, 128)
    for y in (219, 266):
        m.prop("props_interiors/furniture_cabinetdrawer02a", (-529, y, 39), kind="dynamic_override")
    # Years of shift logs on top of the cabinet. The current sheet
    # sits under the little desk lamp on its own side of the hatch.
    for y, cover in ((201, "graylabel01a"), (205, "graylabel01b"), (209, "blue"),
                     (213, "bluelabel"), (217, "greenlabel"), (221, "redlabel")):
        m.prop(LAB+"binder"+cover, (-529, y+3, 78), solid=0, kind="dynamic_override")
    enamel(m, "circuit", (-541, 258, 121), "east", 112, 56, thickness=3)
    m.prop(LAB+"citizenradio", (-410, 136, 39.7), 258, solid=0, kind="dynamic_override")
    # Leave the existing supply conduit accessible between the cabinet
    # and the shift files.
    m.prop(WASTE+"controlroom_filecabinet002a", (-524, 315, 35), kind="dynamic_override")
    m.prop(CITY+"shelfunit01a", (-419, 426, 0), 180, kind="dynamic_override")
    # One old receiver and spare parts, within reach of the switch fitter.
    # Shelf tops in the stock model are at 22.8, 42.2, 59.8 and 77.1.
    for model, at, yaw in ((LAB+"reciever01a", (-405, 426, 45.2), 270),
                           (LAB+"reciever01c", (-404, 426, 50.5), 272),
                           (LAB+"box01b", (-441, 426, 63.1), -5),
                           (LAB+"jar01b", (-428, 426, 65), 12),
                           ("props_junk/cardboard_box004a", (-438, 425, 26.8), 6)):
        m.prop(model, at, yaw, solid=0, kind="dynamic_override")
    m.prop(CITY+"light_domelight02_on", (-415, 224, 158), solid=0)
    m.lamp((-417, 217, 133), NEUTRAL, 110, 255)
    # Service entrance and maintenance bench. The timer pinion is
    # kept near the isolator on the low walk.
    for y in (-416, -124, 184, 393):
        t((-288, y-6, 179), (195, y+6, 196), CONC)
        m.prop(CITY+"light_industrialbell01_on", (-66, y, 180), solid=0)
        m.lamp((-66, y, 141), WARM, 143, 308)
    main(m, "y", -522, 434, -256, 139, 8, STEEL, (-352, -57, 106, 396))
    main(m, "y", -522, 434, -256, 164, 9, ZINC, (-372, -88, 214, 411))
    for y in (-485, -58, 405):
        t((-288, y-4, 131), (-239, y+4, 138), STEEL)
        t((-288, y-4, 157), (-239, y+4, 164), STEEL)
    for y in (-364, -201):
        t((-284, y-6, 0), (-223, y+6, 39), STEEL)
    t((-287, -375, 37), (-216, -190, 42), TIMBER)
    m.prop(PIPE+"valvewheel002", (-244, -227, 45), 31, solid=0)
    m.prop(CITY+"powerbox_damaged", (-288, -308, 49), solid=0, kind="dynamic_override")
    t((-269, -369, 43), (-262, -201, 49), IRON)
    m.prop(CITY+"light_cagelight01_on", (-288, -247, 113), solid=0)
    m.lamp((-236, -240, 97), PUBLIC, 68, 168)
    m.finish()

def spares(m):
    # A drop-front bin under the centre contactor. The pinion itself
    # is a saved inventory reference so it cannot respawn with the BSP.
    t = m.trim
    t((550, 321, LOW), (609, 367, -94), NAVY)
    t((547, 309, -94), (612, 370, -90), STEEL)
    t((547, 344, -90), (612, 357, -74), IRON)
    for x in (548, 609):
        t((x-1, 310, -90), (x+2, 344, -84), ZINC)
    for h in (-114, -103):
        t((553, 318, h-4), (606, 321, h+4), STEEL)
        t((567, 315, h-1), (590, 318, h+1), IRON)
    enamel(m, "tie", (579, 342, -82), "south", 36, 10)
    t((541, 361, -53), (554, 398, -39), STEEL)
    m.prop(CITY+"light_cagelight01_on", (547, 360, -44), 270, solid=0)
    m.lamp((557, 322, -61), WARM, 65, 173)
    m.finish()
    # Keep the duty ledger and the measuring tools by the shutter.
    for name, at, yaw in (("props_junk/garbage_coffeemug001a", (-450, 144, 43), 36),
                          (CITY+"tools_wrench01a", (-249, -337, 43), -63),
                          (CITY+"tools_pliers01a", (-243, -307, 43), 50)):
        m.prop(name, at, yaw, kind="physics", spawnflags=1)
    m.prop(LAB+"clipboard", (-435, 140, 39.7), -7, kind="dynamic_override", solid=0)
    m.prop(LAB+"binderblue", (-437, 131, 41.4), angles=(0, -4, 90), kind="physics", spawnflags=1)
    m.prop("props_junk/trashbin01a", (-354, 91, 20), 26, kind="dynamic_override")
    m.prop(CITY+"gasmeterpipes001a", (-538, 372, 66))
    for at, name in (((-455, 56, 93), "decal_posters001a"), ((-287, -141, 90), "decal_signfire001a"),
                     ((811, -521, -35), "decalconcretedrain002a"), ((-395, 330, 1), "decalrug005a")):
        m.entity("infodecal", at, texture="decals/"+name)


def setup(m):
    m.entity("light_environment", (189, 17, 86), angles="0 142 0", pitch=-47,
             _light="255 226 181 552", _ambient="170 196 231 137", _lightHDR="-1 -1 -1 1",
             _ambientHDR="-1 -1 -1 1", _lightscaleHDR=1, _AmbientScaleHDR=1, SunSpreadAngle=3)
    m.entity("env_tonemap_controller", (32, 132, 133), targetname="city_tone")
    m.entity("env_soundscape", (125, 56, 90), radius=1900, soundscape="d1_canals_pipe_chamber")
    for pt in ((-370, 240, 68), (-60, -303, 57), (164, 63, 81), (555, 164, -36),
               (589, 355, 81), (535, -359, -58)):
        m.entity("env_cubemap", pt, cubemapsize=0)
    for x in (-173, -1, 121):
        for y in (-416, -148, 33, 203, 355):
            m.node(x, y, 6)
    for x in (-491, -348):
        for y in (104, 201, 321):
            m.node(x, y, 6)
    for x in (244, 391, 573, 754):
        m.node(x, 334, 6)
    for x, h in ((5, 6), (59, 7), (123, -26), (183, -61), (259, -106), (340, -122)):
        m.node(x, -305, h)
        m.node(x+224, 188, h)
    for x in (351, 547, 718, 792):
        m.node(x, -358, LOW+6)
        m.node(x, 111, LOW+6)
    for y in (-624, -490, -240, -26):
        m.node(551, y, LOW+6)
    for x, y in ((680, 209), (657, 332), (428, 338)):
        m.node(x, y, LOW+6)


def pumping_station():
    m = District("sky_day01_04")
    masonry(m)
    stairs_and_galleries(m)
    truss(m)
    machinery(m)
    switchboard(m)
    duty_room(m)
    spares(m)
    setup(m)
    return m
