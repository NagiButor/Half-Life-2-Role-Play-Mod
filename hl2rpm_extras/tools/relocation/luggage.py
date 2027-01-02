"""West Station, left luggage and mail sorting.

Passengers arrive from platform one facing the claims desk. Bags go over
the roller table, through the sorting aisle and onto a van. The old mail
office overlooks the aisle and has its own access to the loading dock.
"""
from __future__ import annotations

from architecture import District, Surface, SKY, TRIGGER, ND, fit, sides, out
from civic import enamel, rail
from doorways import portal
from foundry import path as casting
from west import (ASHLAR, STONE, BRICK, BASE, CEILING, CONC, IRON, NEUTRAL,
                  NAVY, PLASTER, PUBLIC, STEEL, TIMBER, WARM, ZINC, WHITE)

TILE = "tile/tilefloor008a"
MOSAIC = "tile/tilefloor010a"
PAVING = "concrete/concretefloor019a"
SCREED = "concrete/concretefloor011a"
WASH = "plaster/plasterwall017a"
OCHRE = "plaster/plasterwall009b"
LINO = "tile/tilefloor001a"
PLANKS = "wood/woodwall002a"
DECK = "metal/metalfloor007a"
GRILLE = Surface("metal/metalfence007a", .17, .17)
SHUTTER = "metal/metaldoor032a"
BOUND = "props_c17/"
LAB = "props_lab/"
FITTING = "props_interiors/"
JUNK = "props_junk/"
STATION = "props_trainstation/"


def shell(m):
    b = m.structural
    # 24 HU load-bearing perimeter masonry. The counter is a partition
    # under the edge of the original iron-and-glass lantern.
    b((-392, -88, -32), (208, 440, 0), sides(top=PAVING))
    b((208, -88, -32), (776, 440, 0), sides(top=Surface(MOSAIC, .17, .17)))
    b((-392, -88, 0), (-368, 440, 192), BRICK)
    b((752, -88, 0), (776, 440, 192), WASH)
    b((-368, 416, 0), (752, 440, 192), WASH)
    b((192, -88, 0), (752, -72, 192), WASH)
    b((-392, -88, 192), (-192, 440, 216), sides(BRICK, bottom=CEILING))
    b((128, -88, 192), (776, 440, 216), sides(BRICK, bottom=CEILING))
    for y in (-88, 416):
        b((-192, y, 192), (128, y+24, 216), BRICK)
    b((-192, -64, 192), (128, 416, 216), SKY)

    # Dispatch office on the west side. Two ways to the dock, one via
    # records and one via the trolley aisle. The party wall blocks sight
    # along the public side of the counter.
    b((-392, -624, -32), (-112, -88, 0), sides(top=TIMBER))
    b((-112, -624, -32), (216, -88, 0), sides(top=PAVING))
    b((-392, -624, 0), (-368, -88, 156), PLASTER)
    b((192, -624, 0), (216, -88, 156), BRICK)
    b((-392, -624, 156), (216, -88, 176), sides(BRICK, bottom=CEILING))
    b((-368, -88, 110), (192, -72, 192), OCHRE)
    for a, c in ((-368, -320), (-236, -29), (115, 192)):
        b((a, -88, 0), (c, -72, 110), OCHRE)
    b((-128, -624, 0), (-112, -88, 44), PLASTER)
    b((-128, -624, 110), (-112, -88, 156), PLASTER)
    for y0, y1 in ((-624, -460), (-354, -326), (-220, -88)):
        b((-128, y0, 44), (-112, y1, 110), PLASTER)

    # Goods inwards and outward bay. A deeper return under the lintel
    # frames the exit from the personnel stair.
    b((-392, -1064, -32), (440, -624, 0), sides(top=SCREED))
    b((-392, -1064, 192), (440, -624, 216), sides(BRICK, bottom=BASE))
    b((-392, -1064, 0), (-368, -624, 192), BRICK)
    b((416, -1064, 0), (440, -624, 192), BRICK)
    b((-368, -1064, 0), (416, -1040, 192), PLASTER)
    b((-368, -640, 110), (416, -624, 192), BRICK)
    for a, c in ((-368, -238), (-157, -48), (96, 416)):
        b((a, -640, 0), (c, -624, 110), BRICK)
    portal(m, "luggage", "baggage", "west", distance=130, label="platforms")
    portal(m, "luggage", "sorting", "west", distance=119, narrow=True, label="exit")
    m.entity("info_player_start", (614, 128, 5), angles="0 180 0")


def lantern(m):
    t = m.trim
    # Daylight and real sky occupy only the wired-glass portion. Give the
    # ribs a lower chord and braces for a readable silhouette from below.
    for x in (-196, 132):
        t((x-7, -72, 168), (x+7, 416, 192), STEEL)
    for y in (-62, 96, 256, 414):
        t((-202, y-5, 156), (142, y+5, 161), IRON)
        t((-197, y-3, 183), (133, y+3, 192), IRON)
        for x in range(-192, 128, 80):
            m.girder("xz", (x, 184), (x+40, 159), y-2, y+2, 3, IRON)
            m.girder("xz", (x+40, 159), (x+80, 184), y-2, y+2, 3, IRON)
        if y in (96, 256):
            t((-211, y-10, 0), (-191, y+10, 172), STEEL)
            t((-216, y-15, 0), (-186, y+15, 28), BASE)
            t((123, y-6, 158), (212, y+6, 170), IRON)
    for x in range(-152, 128, 40):
        t((x-1.5, -64, 187), (x+1.5, 416, 192), IRON)
    for y in range(-24, 416, 40):
        if y not in (96, 256):
            t((-192, y-1.5, 184), (128, y+1.5, 187), IRON)
    m.finish()
    t((-192, -64, 189), (128, 416, 191), sides(bottom="glass/glasswindow007a"))
    m.finish()

def counter(m):
    t = m.trim
    # The sorting rail sits under a deep fascia, carried on the old
    # columns. Full-height mesh separates the returning staff gate, the
    # ticket and parcel window, and the shallow transfer conveyor.
    t((188, -72, 115), (226, 416, 192), NAVY)
    t((186, -72, 112), (231, 416, 118), IRON)
    t((183, -72, 160), (233, 416, 166), STEEL)
    for y in (-66, 35, 84, 170, 280, 386):
        t((198, y-5, 0), (222, y+5, 117), IRON)
        t((194, y-7, 0), (226, y+7, 16), STEEL)
    for a, b in ((40, 79), (175, 275), (391, 416)):
        t((195, a, 0), (224, b, 40), PLANKS)
        t((206, a, 40), (209, b, 112), sides(east=GRILLE, west=GRILLE))
        t((203, a, 77), (213, b, 81), STEEL)
    t((195, 89, 0), (224, 165, 40), PLANKS)
    # A single flush nosing. From the closest talking position a player
    # can turn toward the wicket or slide along the counter in either
    # direction. All of the extra depth for the till is on Ivo's side.
    t((190, 40, 39), (227, 275, 43), sides(IRON, top=TIMBER))
    for a, b in ((40, 89), (165, 275)):
        t((178, a, 39), (190, b, 43), sides(IRON, top=TIMBER))
    t((206, 89, 82), (209, 165, 112), sides(east=GRILLE, west=GRILLE))
    t((201, 89, 79), (218, 165, 83), STEEL)
    # A narrow opening below a raised shutter. Leave 49 HU clear above
    # the rollers for a crouch. The trolley serves as a step.
    t((167, 285, 0), (259, 381, 25), NAVY)
    for y in (287, 379):
        t((162, y-2, 20), (265, y+2, 35), STEEL)
    for x in range(167, 268, 10):
        t((x-4, 290, 26), (x+4, 376, 31), WHITE)
    t((163, 289, 26), (271, 377, 31.2), "tools/toolsplayerclip")
    t((205, 285, 84), (209, 381, 112), Surface(SHUTTER, .24, .24))
    t((201, 285, 80), (215, 381, 85), IRON)
    enamel(m, "staff", (228, -15, 132), "east", 88, 20)
    enamel(m, "counter", (228, 127, 138), "east", 140, 33)
    enamel(m, "parcels", (228, 333, 134), "east", 92, 23)
    m.finish()
    # The gate slides into the wall so neither actor can be struck
    # by a swinging leaf. Ivo has a second release on his side.
    solids = [m.brush((200, -61, 0), (207, 30, 30), NAVY),
              m.brush((202, -61, 30), (205, 30, 109), sides(east=GRILLE, west=GRILLE)),
              m.brush((199, -61, 105), (208, 30, 112), STEEL)]
    for y in (-58, 27):
        solids.append(m.brush((200, y-3, 30), (207, y+3, 106), STEEL))
    m.entity("func_door", (204, -16, 55), targetname="lg_wicket", children=solids,
             speed=81, wait=-1, lip=-2, dmg=0, movedir="0 -90 0", spawnflags=0,
             noise1="Doors.Move8", noise2="Doors.FullOpen8")
    t((175, 46, 46), (196, 56, 66), IRON)
    m.entity("func_button", (174, 51, 54), targetname="lg_unlock", spawnflags=1025,
             wait=.8, sounds=3, children=[m.brush((172, 47, 48), (178, 55, 60),
                                                 "metal/metalwall004a")],
             events=[out("OnPressed", "lg_wicket", "Open")])
    m.prop(BOUND+"light_cagelight02_on", (198, 34, 88), 180, solid=0)
    m.lamp((173, 39, 79), WARM, 47, 114)
    m.finish()


def arrivals(m):
    t = m.trim
    # Glazed tiles and the original coat-rail moulding turn the corner.
    for y in (414, -72):
        t((227, y, 0), (752, y+2, 56), TILE)
        t((227, y-1, 54), (752, y+3, 59), ASHLAR)
        t((228, y-2, 0), (752, y+4, 9), BASE)
        t((228, y-5, 167), (752, y+6, 173), STONE)
    for lo, hi in ((-70, 67), (189, 414)):
        t((749, lo, 0), (752, hi, 56), TILE)
        t((746, lo, 54), (752, hi, 59), ASHLAR)
        t((746, lo, 0), (752, hi, 9), BASE)
    t((744, -70, 167), (752, 413, 173), STONE)
    for x in (314, 650):
        for y in (-72, 400):
            t((x-11, y, 0), (x+11, y+16, 171), ASHLAR)
            t((x-15, y-3, 0), (x+15, y+19, 18), BASE)
            t((x-14, y-3, 158), (x+14, y+19, 168), STONE)
        t((x-14, -72, 171), (x+14, 416, 192), WASH)
    for y in (39, 221, 383):
        t((228, y-6, 180), (746, y+6, 192), CEILING)
    m.finish()
    # The surrounding inset of blue tile marks the original queue.
    for x in (268, 380):
        t((x, 64, 0), (x+7, 240, .5), NAVY)
    t((268, 235, 0), (387, 241, .5), NAVY)
    rail(m, "x", 270, 383, 238, 0, posts=3)
    # The last post must clear the full 76 HU window, plus the hull,
    # so a visitor can reverse towards the trains after using the desk.
    # Share the corner post with the long leg.
    t((381.75, 184.75, -7), (384.25, 187.25, 36), IRON)
    t((382, 186, 17), (384, 237, 19), IRON)
    t((381.25, 186, 35.25), (384.75, 236.25, 38.75), TIMBER)
    m.finish()
    # Fixed seats on both sides of the radiator. Everything left on
    # the floor by the passengers is a real movable object.
    for x in (383, 579):
        m.prop(STATION+"bench_indoor001a", (x, 385, 18.5), -90)
    # The same cast radiator as on the half-landing. Set its feet
    # on the terrazzo. The pipe plates land on y=414 (tile) and y=412
    # (skirting) respectively. Only the radiator itself blocks movement.
    origin = (480, 402, 18.25)
    fixed(m, BOUND+"furnitureradiator001a", origin, -90)
    m.prop(casting("heating_return"), origin, solid=0, fademindist=680, fademaxdist=960)
    m.prop(JUNK+"trashbin01a", (687, 385, 20), kind="dynamic_override")
    m.prop(BOUND+"suitcase001a", (405, 346, 11), -8, kind="physics",
           name="lg_left_case", spawnflags=256)
    m.prop(BOUND+"briefcase001a", (726, 332, 10), 85, kind="physics",
           name="lg_brown_case", spawnflags=256)
    m.prop(JUNK+"pushcart01a", (326, 326, 34), -5, kind="dynamic_override")
    m.prop(BOUND+"lockers001a", (382, -57, 36), 90, kind="dynamic_override")
    m.prop(BOUND+"lockers001a", (432, -57, 36), 90, kind="dynamic_override")
    m.prop(BOUND+"lockers001a", (482, -57, 36), 90, kind="dynamic_override")
    m.prop(STATION+"bench_indoor001a", (575, -41, 18.5), 90)
    from station_clock import clock
    clock(m, "ll_arrivals", (484, 412, 117), -90)
    for y in (128, 328):
        t((479, y-1, 132), (481, y+1, 192), IRON)
        m.prop(BOUND+"lamp_bell_on", (480, y, 127), solid=0)
        m.lamp((480, y, 102), WARM, 192 if y == 128 else 138, 310)
    m.prop(BOUND+"light_domelight02_on", (285, 128, 192), solid=0)
    m.lamp((286, 126, 144), NEUTRAL, 155, 287)
    m.lamp((695, 137, 109), PUBLIC, 82, 199)
    m.finish()

def fixed(m, model, pos, yaw=0, *, solid=6, **kwargs):
    m.prop(model, pos, yaw, solid=solid, kind="dynamic_override", **kwargs)


def racks(m):
    # Each row is 79 by 21. Shelf planes were measured on the model.
    # Loose bags go on top or on the floor. The big loading aisle is clear
    # from the conveyor to the bay so a loaded hand truck can turn in it.
    for x in (-305, -224, -143, -62, 19):
        fixed(m, BOUND+"shelfunit01a", (x, 399, 0), 180)
    # Four banks of numbered deposits, each with a pair of stalls per
    # shelf. The enamel strip is screwed into the wall above the top bags.
    for bank, y in enumerate((40, 121, 202, 283)):
        fixed(m, BOUND+"shelfunit01a", (-354, y, 0), -90)
        enamel(m, f"rack{bank}", (-366, y, 128), "east", 54, 13)
    # Mount the lamps between the numbered plates, on steel brackets
    # which bring the light out into the aisle, clear of the top bags.
    for y in (80, 243):
        m.trim((-368, y-1, 141), (-320, y+1, 144), STEEL)
        m.trim((-324, y-3, 124), (-320, y+3, 142), STEEL)
        m.prop(BOUND+"light_cagelight02_on", (-324, y, 134), 180, solid=0)
        m.lamp((-328, y, 112), WARM, 96, 205)
    for x, yaw, case in ((-319, 5, "suitcase"), (-286, -5, "briefcase"),
                         (-209, 4, "briefcase"), (-153, -2, "suitcase"), (27, 7, "suitcase")):
        fixed(m, BOUND+case+"001a", (x, 399, 103 if case == "suitcase" else 101.6),
              yaw, solid=0)
    # Upper stalls hold the late train's checked cases. The fourth
    # bank has already been collected except for two unclaimed pieces.
    for y, height in ((23, 3), (57, 3), (55, 42), (23, 60),
                      (104, 23), (139, 23), (137, 77), (103, 42),
                      (187, 60), (219, 42), (187, 3), (266, 3)):
        fixed(m, BOUND+"suitcase001a", (-354, y, height+6), angles=(0, 90, 90), solid=0)
    for y, height in ((24, 23), (56, 60), (100, 77), (220, 60), (297, 42)):
        fixed(m, BOUND+"briefcase001a", (-354, y, height+4), angles=(0, 90, 90), solid=0)
    for y, name in ((44, "suitcase"), (102, "briefcase"), (144, "suitcase")):
        fixed(m, BOUND+name+"001a", (-354, y, 103 if name == "suitcase" else 101.6),
              90, solid=0)
    for x, height in ((-311, 23), (-272, 60), (-221, 42), (-203, 23),
                      (-137, 3), (-51, 3), (-38, 3), (-80, 42), (4, 77)):
        fixed(m, JUNK+"cardboard_box004a", (x, 398, height+4), solid=0)
    # An unclaimed parcel on the serving side of the counter.
    fixed(m, BOUND+"cashregister01a", (195, 198, 55.2), -92)
    m.prop(JUNK+"cardboard_box004a", (218, 223, 48), 8, kind="physics",
           name="lg_package", spawnflags=256)
    # Site of the document hand-off. The shutter above the sign was bent
    # up to get the larger cases back from the loading platform.
    fixed(m, BOUND+"briefcase001a", (218, 68, 51.6), -81, solid=0)
    m.lamp((97, 298, 110), PUBLIC, 67, 214)
    m.prop(BOUND+"light_cagelight02_on", (-42, -72, 117), 90, solid=0)
    m.lamp((-42, -36, 89), NEUTRAL, 76, 210)


# Timed to the two pauses in the telephone take. No character name is
# printed before the caller has actually given one.
LINE_WORDS = (
    (0.00, 2.78, "Parcels? Canal Nine. Stair C, red door."),
    (2.94, 1.46, "Two knocks."),
    (4.56, 3.28, "You haven't put my name in that book, have you?"),
)


def parcels_line(m):
    """Live extension on the pier between the office and the cart lane."""
    # The hook shares the cabinet origin in the supplied model. The
    # button follows the handset face, just clear of the coin box.
    x = -177
    at = (x, -60, 36.25)
    t = m.trim
    t((x-18, -72, 28), (x+18, -69, 84), TIMBER)
    t((x-20, -72, 82), (x+20, -47, 85), STEEL)
    # Old clock conduit diverted at the splice above the timber board.
    t((x-1, -71, 85), (x+1, -69, 146), ZINC)
    t((x-4, -72, 142), (x+4, -66, 150), STEEL)
    t((x+4, -71, 145), (189, -69, 147), ZINC)
    for u in (-105, -25, 67, 159):
        t((u-1, -72, 143), (u+1, -68, 149), STEEL)
    m.prop(STATION+"payphone001a", at, 90)
    from cradle import receiver, MOTION
    receiver(m, at, 90, "lg_handset", "lg_phone")
    m.entity("func_button", (x, -48, 51), targetname="lg_phone", spawnflags=1025,
             ResponseContext=MOTION+",rpm_control:Telephone",
             sounds=0, wait=.6, children=[m.brush((x-11, -51, 34), (x+11, -47, 68),
                                                  "tools/toolsinvisible")])
    for tag, radius, volume in (("bell", 642, 8), ("line", 292, 10)):
        m.entity("ambient_generic", (x, -45, 57), targetname="lg_"+tag, radius=radius,
                 health=volume, message="city27/west/"+tag+".wav", spawnflags=48)
    for i, (_, hold, words) in enumerate(LINE_WORDS):
        m.entity("game_text", (x, -47, 61+i), targetname=f"lg_words{i}",
                 message=words, color="245 230 187", x=-1, y=.71, effect=0,
                 channel=3, fadein=.04, fadeout=.09, holdtime=hold, spawnflags=1)
    m.finish()


def records(m):
    t = m.trim
    # Frames on the public side of the dispatch office face the cool
    # passage. The paper log on the desk is visible through both panes.
    for y in (-407, -273):
        t((-134, y-57, 40), (-107, y+57, 45), TIMBER)
        for u in (-53, 0, 53):
            t((-122, y+u-2, 45), (-115, y+u+2, 110), IRON)
        t((-122, y-53, 86), (-115, y+53, 89), IRON)
        glass = fit("glass/glasswindow007a")
        t((-120, y-53, 45), (-118, y+53, 110), sides(east=glass, west=glass))
    t((-367, -621, 0), (-364, -88, 8), TIMBER)
    t((-133, -621, 0), (-128, -88, 8), TIMBER)
    t((-368, -618, 111), (-128, -610, 120), TIMBER)
    t((-368, -104, 111), (-128, -95, 120), TIMBER)
    for y in (-535, -164):
        t((-368, y-7, 138), (-128, y+7, 156), TIMBER)
    m.finish()
    for a, c, y in ((-320, -236, -81), (-238, -157, -633)):
        for x in (a+1, c-1):
            t((x-4, y-11, 0), (x+4, y+11, 110), STEEL)
        t((a, y-11, 104), (c, y+11, 111), STEEL)
    # Look west through the staff wicket. The office entrance is almost
    # edge-on from here. Hang its projecting sign above head height on
    # the corner of the return. From the aisle, label both lintels.
    t((-233, -72, 139), (-227, -65, 150), IRON)
    t((-232, -66, 142), (-228, 26, 146), STEEL)
    for y in (-55, 14):
        t((-231, y-1, 129), (-229, y+1, 143), IRON)
    enamel(m, "mail_turn", (-229, -20, 122), "east", 88, 21)
    enamel(m, "mail_office", (-278, -69, 126), "north", 90, 21)
    enamel(m, "loading", (43, -69, 126), "north", 91, 21)
    fixed(m, FITTING+"furniture_desk01a", (-175, -327, 19.6), 180)
    fixed(m, BOUND+"chair_office01a", (-222, -332, 0), 21)
    for y in (-193, -242, -536):
        fixed(m, FITTING+"furniture_cabinetdrawer02a", (-354, y, 39), 0)
    fixed(m, LAB+"desklamp01", (-173, -348, 48.2), 178, solid=0)
    # The carbon copy is a takeable CK item. Leave this part of the desk bare.
    m.lamp((-188, -341, 60), (255, 190, 119), 28, 106)
    m.prop(BOUND+"light_domelight02_on", (-246, -364, 156), solid=0)
    m.lamp((-246, -364, 132), WARM, 132, 277)
    for j, tint in enumerate(("blue", "redlabel", "blue", "greenlabel", "graylabel01b")):
        fixed(m, LAB+"binder"+tint, (-350, -229-j*3.9, 78), 0, solid=0)
    fixed(m, BOUND+"furnitureradiator001a", (-148, -509, 19), 180)
    # Recessed supply tray by the back door, away from the document trace.
    t((-368, -484, 42), (-339, -417, 45), TIMBER)
    t((-341, -484, 45), (-339, -417, 48), STEEL)
    for y in (-483, -418):
        t((-368, y-1, 45), (-339, y+1, 48), STEEL)
        t((-368, y-1, 27), (-364, y+1, 42), IRON)
        t((-368, y-1, 39), (-343, y+1, 42), IRON)
    fixed(m, LAB+"box01a", (-353, -430, 49.1), 21, solid=0)
    m.entity("item_healthvial", (-353, -460, 53), targetname="lg_vial", angles="0 145 0")
    m.finish()


def loading(m):
    t = m.trim
    # Stripes in the old paving show where the hand carts turn. They
    # run out at the south shutter of the van bay.
    for x in (-31, 93):
        t((x, -780, 0), (x+3, -87, .6), "metal/metalwall004a")
    for y in (-108, -364, -594):
        for x in (-106, 186):
            t((x-6, y-8, 0), (x+6, y+8, 148), STEEL)
            t((x-9, y-12, 0), (x+9, y+12, 29), IRON)
        t((-112, y-9, 136), (192, y+9, 156), IRON)
    for z in (84, 103):
        t((178, -624, z), (184, -88, z+5), ZINC)
    m.prop(BOUND+"light_industrialbell01_on", (38, -207, 156), solid=0)
    m.prop(BOUND+"light_industrialbell01_on", (38, -499, 156), solid=0)
    for y in (-207, -499):
        m.lamp((38, y, 113), NEUTRAL, 163, 266)
    fixed(m, JUNK+"pushcart01a", (138, -265, 34), 89)
    fixed(m, JUNK+"cardboard_box001a", (138, -268, 29.4), 0, solid=0)
    m.finish()
    # Goods lift shutter, loading bumpers and guide track.
    t((-153, -1040, 0), (166, -1032, 150), Surface(SHUTTER, .35, .25))
    for x in (-151, 165):
        t((x-9, -1040, 0), (x+9, -1023, 160), STEEL)
        t((x-14, -1040, 0), (x+14, -1018, 33), BASE)
    t((-166, -1040, 147), (180, -1018, 166), IRON)
    t((-151, -1032, 0), (165, -1006, 2), DECK)
    t((-142, -1032, 0), (156, -1026, 8), ZINC)
    enamel(m, "parcels", (6, -1016, 157), "north", 87, 18)
    for x in (-243, 6, 269):
        t((x-10, -1040, 164), (x+10, -640, 192), IRON)
        if x == 6:
            continue
        for y in (-1031, -647):
            t((x-11, y-9, 0), (x+11, y+9, 166), IRON)
            t((x-17, y-14, 0), (x+17, y+14, 36), BASE)
            m.girder("yz", (y, 115), (y+(65 if y < -800 else -65), 169), x-5, x+5, 8, STEEL)
    for x in (-78, 206):
        m.prop(BOUND+"light_industrialbell01_on", (x, -839, 192), solid=0)
        m.lamp((x, -839, 145), PUBLIC if x < 0 else WARM, 235, 347)
    m.prop(BOUND+"light_cagelight01_on", (416, -959, 102), 180, solid=0)
    m.lamp((386, -956, 89), WARM, 54, 143)
    m.prop(BOUND+"light_cagelight02_on", (-362, -697, 98), solid=0)
    m.lamp((-333, -697, 88), WARM, 91, 220)
    fixed(m, BOUND+"furniturepipecluster001a", (-338, -944, 64))
    fixed(m, JUNK+"wood_pallet001a", (280, -723, 5), 6)
    fixed(m, JUNK+"cardboard_box001a", (269, -727, 21), 0)
    fixed(m, JUNK+"cardboard_box002a", (301, -727, 21), 0)
    m.prop(JUNK+"cardboard_box004a", (301, -732, 39), 5, kind="physics", name="lg_box")
    m.finish()


def setting(m):
    m.entity("light_environment", (61, 67, 134), angles="0 142 0", pitch=-47,
             _light="255 226 181 552", _ambient="170 196 231 137", _lightHDR="-1 -1 -1 1",
             _ambientHDR="-1 -1 -1 1", _lightscaleHDR=1, _AmbientScaleHDR=1, SunSpreadAngle=3)
    m.entity("env_tonemap_controller", (55, 57, 75), targetname="city_tone")
    for x, y in ((433, 115), (-57, 174), (-267, -337), (36, -339), (0, -801)):
        m.entity("env_cubemap", (x, y, 65), cubemapsize=0)
    m.entity("env_soundscape", (94, 121, 87), radius=968, soundscape="d1_trainstation.Turnstyle")
    # Door and aisle links are kept straight across the narrow openings.
    for row, xs in (
        (308, (-283, -95, 56, 438, 618)), (129, (-283, -87, 130, 280, 441, 616)),
        (-14, (-277, -95, 40, 135, 263, 452, 620)),
        (-158, (-277, 35)), (-320, (-287, 35)), (-529, (-276, -193, 35)),
        (-689, (-197, 35, 154)), (-817, (-211, 20, 143)), (-913, (-211, 20, 288))):
        for x in xs:
            m.node(x, row, 6)


def left_luggage():
    m = District("sky_day01_04")
    shell(m)
    lantern(m)
    counter(m)
    arrivals(m)
    racks(m)
    parcels_line(m)
    records(m)
    loading(m)
    setting(m)
    return m
