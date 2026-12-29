"""The concourse, waiting room and allocation office at West Station.

Platform and street meet on the same datum. Windows flank the south doors.
There is enough street beyond them for the iron canopy and the descending
steps to be visible. Their setting out is shared with the outdoor BSP.
"""
from __future__ import annotations

import math

from architecture import Surface, fit, out, sides, ND
from civic import enamel, rail
from doorways import portal
from railway import (ASHLAR, BASE, BRICK, CEILING, CONC, CORNICE, CURB,
                     GRANITE, IRON, LIME, NAVY, NEUTRAL, PLASTER, POST,
                     PUBLIC, RUBBLE, SLABS, STATION, STEEL, STONE, TILES,
                     TIMBER, WARM, WHITE, ZINC)

FRONT = -1152
SIDE_AXIS = 294
DATUM = 118
GLASS = STATION+"001a"
SHUTTER = "metal/metaldoor032a"
RAIL_TILES = Surface("tile/tilefloor008a", .16, .16)
WOOD = "wood/woodwall002a"
GREEN = "plaster/plasterwall017a"
ARCHIVE = "plaster/plasterwall009b"


def segment(cx, base, rx, rz, i, n):
    """Integer setting out for the voussoirs, mullions and radial bars."""
    a = i * math.pi/n
    return cx-round(rx*math.cos(a)), base+round(rz*math.sin(a))


def head(m, axis, face, inner, right, *, base=DATUM, rise=48, width=10, stones=12,
         outside=False, body=ASHLAR):
    """A segmental arch with a masonry spandrel and a pitched keystone.

    'right' is the signed depth into the masonry when seen from the room.
    The rectangular world opening stays simple for VIS.
    """
    t = m.trim
    def depth(a, b):
        return sorted((face+right*a, face+right*b))
    rim = [segment(axis, base, inner, rise, i, stones) for i in range(stones+1)]
    outer = [segment(axis, base, inner+width, rise+width, i, stones) for i in range(stones+1)]
    for i in range(stones):
        p, q = rim[i:i+2]
        u, v = outer[i:i+2]
        # The voussoirs are a course of their own. The recessed soffit
        # avoids the paper-thin feel of a window cut from a flat plane.
        m.detail.append(m.prism("xz", (p, q, (q[0], base+rise+width+4),
                                        (p[0], base+rise+width+4)), *depth(0, 22), body))
        mat = STONE if i%2 else LIME
        m.detail.append(m.prism("xz", (p, q, v, u), *depth(-9, 0), mat, 8))
    m.detail.append(m.prism("xz", ((axis-7, base+rise-3), (axis+7, base+rise-3),
                                    (axis+10, base+rise+width+5),
                                    (axis-10, base+rise+width+5)), *depth(-12, -9), STONE, 8))
    for x in (axis-inner-5, axis+inner+5):
        lo, hi = depth(-11, 3)
        t((x-width, lo, base-7), (x+width, hi, base), STONE)
    if outside:
        return
    # The vertical bars stop at the springing line. Five radial bars
    # carry the small panes over the top of each window.
    lo, hi = depth(9, 15)
    t((axis-inner, lo, base-5), (axis+inner, hi, base), STEEL)
    # Miter the rim on the integer vertices of the stone arch. Keep
    # each radial in its own plane behind the stop so VBSP cannot saw
    # the adjacent sloping heads into near-zero faces.
    stop = [segment(axis, base, inner-5, rise-5, i, stones) for i in range(stones+1)]
    for i in range(stones):
        m.detail.append(m.prism("xz", (stop[i], stop[i+1], rim[i+1], rim[i]),
                                lo, hi, STEEL, 12))
    lo, hi = depth(15, 20)
    for i in range(2, stones, 2):
        bottom = axis+(i-stones//2)*3
        x, z = segment(axis, base, inner-3, rise-3, i, stones)
        m.detail.append(m.prism("xz", ((bottom-2, base), (bottom+2, base),
                                        (x+2, z), (x-2, z)), lo, hi, IRON, 12))
    m.finish()


def landing(m, y, *, view=False):
    """Station forecourt. y is the plane of the main entrance.

    The extended canopy cantilevers over the doors only. The glass to
    either side still gets daylight. Its pair of columns frames the way
    down to the wide middle stair.
    """
    b, t = m.structural, m.trim
    b((-992, y-304, -48), (992, y-32, 0), sides(BASE, top=GRANITE))
    for x in (-159, 159):
        t((x-15, y-218, 0), (x+15, y-188, 20), RUBBLE)
        t((x-10, y-213, 20), (x+10, y-193, 57), STEEL)
        t((x-12, y-215, 57), (x+12, y-191, 62), IRON)
        t((x-6, y-209, 62), (x+6, y-197, 180), IRON)
        t((x-10, y-213, 177), (x+10, y-193, 190), STEEL)
        m.girder("yz", (y-203, 137), (y-147, 189), x-3, x+3, 6, IRON)
        for d in (-1, 1):
            m.girder("xz", (x, 145), (x+d*47, 190), y-205, y-201, 5, IRON)
    for offset in (-203, -44):
        t((-243, y+offset-4, 188), (243, y+offset+4, 199), IRON)
        t((-246, y+offset-6, 188), (246, y+offset+6, 191), STEEL)
    for x in (-240, -160, -80, 0, 80, 160, 240):
        m.girder("yz", (y-232, 201), (y-32, 222), x-3, x+3, 7, IRON)
        if x < 240:
            m.girder("yz", (y-230, 201), (y-32, 222), x+3, x+77, 3, ZINC)
    t((-249, y-239, 192), (249, y-229, 207), STEEL)
    m.finish()
    # Allow passengers to turn towards the kiosks at the foot of the
    # stairs without having to step off a second kerb.
    for step in range(6):
        back = y-304-step*14
        t((-189, back-14, -48), (189, back, -6-step*6), sides(CONC, top=CURB))
    for sign in (-1, 1):
        x0, x1 = sorted((sign*189, sign*214))
        t((x0, y-397, -48), (x1, y-304, 1), ASHLAR)
        t((x0-2, y-400, 1), (x1+2, y-297, 8), STONE)
        a, c = sorted((sign*214, sign*982))
        t((a, y-322, -48), (c, y-298, 4), RUBBLE)
        rail(m, "x", a+5, c-5, y-310, 4, posts=9, wood=False)
        m.finish()
    if view:
        b((-992, y-944, -112), (992, y-304, -42), sides(top=SLABS))
        b((-992, y-304, -112), (992, y-32, -48), ND)


def street_front(m):
    b, t, y = m.structural, m.trim, FRONT
    # Three structural openings with stone returns. The south wall is
    # 32 HU thick. The door recess lies 8 HU ahead of its backing.
    b((-960, y-32, 175), (960, y, 352), sides(BRICK, north=LIME))
    a = -960
    for cx, half in ((-SIDE_AXIS, 87), (0, 112), (SIDE_AXIS, 87)):
        x0, x1 = cx-half, cx+half
        b((a, y-32, 0), (x0, y, 175), ASHLAR)
        a = x1
        if cx:
            b((x0, y-32, 0), (x1, y, 45), RUBBLE)
            t((x0-15, y-34, 43), (x1+15, y+11, 49), STONE)
            glass_base = 49
        else:
            b((-57, y-32, 0), (57, y-8, 118), STEEL)
            glass_base = 4
            portal(m, "station", "westexit", "north", distance=118)
            for x in (-57, 57):
                t((x-5, y-19, 0), (x+5, y, DATUM), NAVY)
            for a0, a1 in ((x0, -57), (57, x1)):
                t((a0, y-18, 0), (a1, y-14, 32), NAVY)
            for x in (-87, 87):
                t((x-2, y-21, 32), (x+2, y-10, DATUM), IRON)
        # Non-emissive stock glazing can follow the outdoor light.
        t((x0, y-24, glass_base), (x1, y-22, 170),
          sides(north=Surface(GLASS, .26, .27)))
        for x in (x0, x1):
            t((x-4, y-22, glass_base), (x+4, y-8, DATUM), STEEL)
        if cx:
            for x in (cx-44, cx, cx+44):
                span = 4 if x == cx else 2
                t((x-span, y-22, 49), (x+span, y-9, DATUM), IRON)
            t((x0, y-21, 87), (x1, y-10, 90), STEEL)
        for x in (x0-5, x1+5):
            t((x-6, y, 0), (x+6, y+8, DATUM-7), LIME)
            t((x-9, y, 0), (x+9, y+13, 39), RUBBLE)
        head(m, cx, y, half, -1)
    b((a, y-32, 0), (960, y, 175), ASHLAR)
    for a, c in ((-559, -444), (-404, -188), (-148, 148), (188, 404), (444, 559)):
        t((a, y, 185), (c, y+8, 194), CORNICE)
    landing(m, y, view=True)
    # The first bridge pier is all one can see of the viaduct from a
    # seated passenger's height behind the wired glass.
    for x in (-676, 484):
        t((x-32, y-856, -42), (x+32, y-716, 203), CONC)
        t((x-74, y-895, 169), (x+74, y-672, 202), BASE)
    t((-992, y-939, 202), (992, y-620, 228), BASE)
    t((-992, y-631, 225), (992, y-619, 265), CONC)
    m.finish()

def fixed(m, model, at, yaw=0, *, solid=6, **settings):
    """Only for fittings with prop_data that disallows prop_static."""
    m.prop(model, at, yaw, solid=solid, kind="dynamic_override",
           fademindist=680, fademaxdist=960, DisableBoneFollowers=int(not solid),
           disableshadows=int(not solid), **settings)


def writing_slope(m):
    """A carbon copy facing the passenger. Keep every part clear of the use trace."""
    # A shallow wooden lectern with a retaining strip. The receipt variants
    # share one footprint. Only the one picked by the housing clerk is drawn.
    m.entity("func_brush", (556, -831, 45), solidity=1, disableshadows=1,
             children=[
                 m.prism("xz", ((547, 42), (565, 42), (565, 49), (547, 43)),
                         -850, -812, TIMBER, 4, edge=[WOOD, ND, WOOD, NAVY]),
                 m.brush((546, -850, 42), (547, -812, 44), STEEL, 4)])
    for name in ("open", "issued", "amended"):
        # Rotate local U onto -Y and run V down the inclined top, towards -X.
        card = Surface("city27/rail/entry_"+name, fit=(512, 256), rotate=True)
        m.entity("func_brush", (556, -831, 46.5), targetname="ws_copy_"+name,
                 solidity=1, StartDisabled=1, disableshadows=1,
                 children=[m.prism("xz", ((547, 43), (565, 49), (565, 50), (547, 44)),
                                   -848, -814, WOOD, 4, edge=[WOOD, ND, WOOD, card])])
    m.entity("ambient_generic", (564, -840, 55), targetname="ws_stamp",
             message="physics/cardboard/cardboard_box_impact_hard4.wav",
             pitch=113, pitchstart=113, health=5, radius=190, spawnflags=48)


def records(m):
    """The files pass from the active tray on the left to the terminal on the right."""
    t = m.trim
    for y in (-1004, -960, -716, -672):
        m.prop("props_interiors/furniture_cabinetdrawer02a", (755, y, 39), 180)
    # Back counter and scuff board, below the old station clock. Leave the
    # plaster behind the clerk clear when viewed from the public side.
    t((714, -921, 0), (764, -755, 37), GREEN)
    t((710, -924, 37), (765, -752, 41), TIMBER)
    t((764, -924, 0), (776, -752, 48), WOOD)
    t((762, -924, 47), (776, -752, 50), TIMBER)
    m.prop("props_trainstation/trainstation_clock001", (773.75, -907, 106), 180, solid=0)
    fixed(m, "props_lab/filecabinet02", (733, -783, 56), 180)
    t((715, -797, 71), (751, -769, 73), WOOD)
    for j, file in enumerate(("blue", "graylabel01a", "redlabel", "graylabel01b", "greenlabel")):
        fixed(m, "props_lab/binder"+file, (731, -791+j*4, 73), 180, solid=0)
    # Metal in-tray with the loose sheets underneath the top shelf.
    for y in (-826, -801):
        t((717, y, 41), (749, y+1, 58), STEEL)
    for z in (47, 57):
        t((717, -825, z), (749, -801, z+1), STEEL)
    fixed(m, "props_c17/paper01", (727, -809, 42.6), -5, solid=0)
    fixed(m, "props_lab/monitor02", (742, -889, 41), 163, solid=0)
    fixed(m, "props_c17/computer01_keyboard", (718, -882, 41), 168, solid=0)
    fixed(m, "props_c17/chair_stool01a", (666, -894, 0), 194)
    fixed(m, "props_c17/cashregister01a", (574, -719, 54.25), -86, solid=0)
    fixed(m, "props_lab/desklamp01", (576, -863, 51), -166, solid=0)
    fixed(m, "props_junk/garbage_coffeemug001a", (570, -808, 44.9), 113, solid=0)
    writing_slope(m)


def allocation(m):
    """The three original ticket windows converted to a single housing desk."""
    b, t = m.structural, m.trim
    # Morning only. Two shutters down and an empty work bay on each side.
    b((560, -1152, 0), (960, -1044, 202), ASHLAR)
    b((560, -620, 0), (960, -512, 202), ASHLAR)
    b((560, -1044, 145), (808, -620, 202), sides(ASHLAR, bottom=CEILING))
    b((776, -1044, 0), (960, -620, 145), ARCHIVE)
    b((560, -1044, 0), (580, -620, 40), BASE)
    for y0, y1 in ((-1044, -1022), (-914, -886), (-778, -750), (-642, -620)):
        b((560, y0, 40), (580, y1, 145), WOOD)
        t((547, y0-1, 0), (561, y1+1, 131), WOOD)
        t((543, y0-3, 0), (561, y1+3, 13), IRON)
        t((543, y0-4, 103), (560, y1+4, 111), IRON)
        t((543, y0-4, 111), (560, y1+4, 119), STEEL)
        t((541, y0+4, 48), (548, y1-4, 98), TIMBER)
    t((555, -1046, 1), (560, -618, 37), WOOD)
    t((550, -1048, 0), (558, -617, 9), IRON)
    # Service ledge, shoulders of the opening and the box of the blind.
    for a, c in ((-1051, -864), (-800, -613)):
        t((537, a, 37), (588, c, 42), TIMBER)
        t((535, a, 37), (539, c, 41), STEEL)
    t((546, -864, 37), (580, -800, 42), TIMBER)
    t((544, -864, 37), (548, -800, 41), STEEL)
    t((544, -1051, 112), (580, -613, 143), NAVY)
    t((535, -1054, 142), (582, -610, 149), STEEL)
    t((540, -1058, 149), (593, -606, 153), IRON)
    for i, y in enumerate((-696, -832, -968), 1):
        for sign in (-1, 1):
            lo, hi = sorted((y+32*sign, y+54*sign))
            t((560, lo, 42), (564, hi, 111), sides(west=Surface(GLASS, .16, .19)))
            t((552, lo, 42), (563, hi, 45), NAVY)
            p = y+32*sign
            t((551, p-3, 42), (564, p+3, 112), IRON)
        t((550, y-55, 91), (565, y+55, 96), IRON)
        t((554, y-55, 96), (579, y+55, 112), STEEL)
        if i != 2:
            t((558, y-32, 43), (561, y+32, 94),
              sides(IRON, west=fit(SHUTTER)))
            t((552, y-33, 42), (560, y+33, 47), STEEL)
            enamel(m, "closed", (552, y, 62), "west", 47, 12, thickness=5)
            enamel(m, f"platform{i}", (541, y, 127), "west", 23, 23, thickness=5)
        else:
            # The unobstructed lower passage is important for the trace
            # from the customer's eyes to the clerk's chest.
            for off in (-22, -11, 0, 11, 22):
                t((557, y+off-1, 78), (559, y+off+1, 91), IRON)
            t((555, y-32, 76), (560, y+32, 79), STEEL)
            enamel(m, "registry", (540, y, 126), "west", 104, 24, thickness=6)
            m.prop("props_c17/light_cagelight02_on", (544, y, 106), 180, solid=0)
            m.lamp((506, y, 95), NEUTRAL, 56, 164)
            m.lamp((564, y-32, 75), WARM, 8, 110)
        m.finish()
    records(m)
    m.prop("props_c17/light_domelight02_on", (667, -828, 145), solid=0)
    m.lamp((676, -831, 108), WARM, 98, 241)
    # The serving aperture faces west. The low bounce from the glass
    # above the ledge reaches people waiting at the closed shutters too.
    m.lamp((448, -850, 78), (248, 221, 177), 46, 184)
    m.node(612, -830, 6, zone="allocation_counter")
    m.node(657, -694, 6, zone="allocation_counter")
    m.node(657, -965, 6, zone="allocation_counter")
    m.node(483, -832, 6)
    # Non-slip tiled area in place of the worn floor along the counter.
    t((391, -952, 0), (552, -711, 1), sides(IRON, top=RAIL_TILES))
    for y in (-954, -711):
        t((390, y, 0), (542, y+2, 1), IRON)
    m.finish()

def waiting(m):
    """An unheated waiting area by the station phones, opposite the desk."""
    t = m.trim
    for start, end in ((-1151, -958), (-837, -553)):
        t((-560, start, 0), (-555, end, 39), RUBBLE)
        t((-560, start, 38), (-552, end, 44), CORNICE)
        t((-560, start, 0), (-553, end, 8), STONE)
        t((-560, start, 139), (-552, end, 151), STONE)
    # Street phones. Only the first retains a handset.
    for x in (-511, -463):
        base = (x, -1128, 36.25)
        m.prop(POST+"payphone001a", base, 90)
        if x == -511:
            # The offset to the cradle is already in the handset mesh.
            fixed(m, POST+"payphone_reciever001a", base, 90, solid=0, name="ws_receiver")
            m.entity("func_button", (x, -1116, 51), targetname="ws_payphone",
                     spawnflags=1025, sounds=0, wait=1.4,
                     children=[m.brush((x-10, -1119, 34), (x+10, -1115, 68), "tools/toolsinvisible")],
                     events=[out("OnPressed", "ws_receiver", "Disable"),
                             out("OnPressed", "ws_receiver", "Enable", delay=1.1)])
    # Low reading light under the directory shelf. The projecting stone
    # pier ends at x=-443 and the sign above has its own line of sight.
    t((-540, -1152, 82), (-446, -1102, 86), TIMBER)
    t((-540, -1105, 80), (-446, -1101, 86), IRON)
    for x in (-538, -452):
        t((x, -1152, 56), (x+4, -1148, 82), IRON)
        m.detail.append(m.prism("yz", [(-1148, 59), (-1148, 82), (-1111, 82)], x, x+4, STEEL))
    m.prop("props_c17/light_domelight02_on", (-488, -1115, 82), solid=0)
    m.lamp((-488, -1107, 68), NEUTRAL, 23, 123)
    t((-500, -1152, 42), (-474, -1149, 62), IRON)
    enamel(m, "extension", (-487, -1148, 52), "north", 24, 18, thickness=1)
    enamel(m, "phones", (-489, -1148, 107), "north", 84, 19, thickness=4)
    # Back-to-back seats form an island. Leave 96 HU for the line to
    # the parcels door, plus a direct route to the foot of the stair.
    for y in (-637, -745):
        m.prop(POST+"bench_indoor001a", (-531, y, 18.5), 0)
    # Keep the approach from the stairs to both receivers clear of solid props.
    m.prop(POST+"trashcan_indoor001b", (-168, -915, 20))
    # The bare cradle on the right is above Judit's luggage. The loose
    # handle is wired to the phone stand. A player can search it without
    # carrying the quest interaction away or obstructing the live phone.
    fixed(m, "props_c17/suitcase001a", (-464, -1109, 10.3), 0, solid=0,
          name="ws_left_case")
    m.entity("func_button", (-464, -1109, 10), targetname="wq_bag",
             spawnflags=1025, wait=.8, sounds=0,
             children=[m.brush((-480, -1116, 0), (-448, -1102, 20), "tools/toolsinvisible")])
    m.entity("ambient_generic", (-464, -1101, 18), targetname="wq_clasp", health=5, radius=365,
             message="doors/door_latch1.wav", spawnflags=48)
    for x in (-205, -131):
        m.prop(POST+"bench_indoor001a", (x, -836, 18.5), 180 if x < -168 else 0)
    t((-187, -876, 0), (-148, -796, 12), RUBBLE)
    t((-192, -883, 12), (-144, -789, 42), WOOD)
    t((-195, -886, 42), (-141, -786, 46), TIMBER)
    fixed(m, "props_c17/paper01", (-160, -808, 48), 32, solid=0)
    # The room has not been refitted since transfers took over the old
    # ticket desk. The route board is being used for civic notices.
    t((-558, -803, 58), (-550, -587, 130), WOOD)
    enamel(m, "ledger", (-547, -696, 95), "east", 202, 62, thickness=4)
    for x in (-294, 294):
        fixed(m, "props_c17/furnitureradiator001a", (x, -1135, 18.25), 90)
        # Pipes enter the wall below the sill, on both sides of the fins.
        for off in (-31, 31):
            t((x+off-2, -1152, 25), (x+off+2, -1130, 29), STEEL)
            t((x+off-2, -1135, 4), (x+off+2, -1131, 25), IRON)
        t((x-32, -1135, 5), (x+32, -1131, 8), IRON)
    m.finish()


def ticket_hall(m):
    t = m.trim
    allocation(m)
    waiting(m)
    # The sprung brackets are the same casting on each side of the hall.
    for x in (-424, -168, 168, 424):
        for y, yaw in ((-750, 180), (-918, 0)):
            m.prop(POST+"ceiling_arch001a", (x, y, 131), yaw, solid=0)
        for y in (-684, -984):
            t((x-22, y-22, 15), (x+22, y+22, 21), STONE)
            t((x-19, y-19, 166), (x+19, y+19, 171), CORNICE)
            t((x-22, y-22, 180), (x+22, y+22, 185), STONE)
        t((x-19, -1152, 0), (x+19, -1133, 183), ASHLAR)
        t((x-23, -1152, 0), (x+23, -1129, 23), RUBBLE)
        t((x-24, -1152, 164), (x+24, -1128, 180), STONE)
    for y in (-684, -984):
        for a, c in ((-560, -444), (-404, -188), (-148, 148), (188, 404), (444, 560)):
            t((a, y-10, 188), (c, y+10, 202), ASHLAR)
            t((a, y-14, 182), (c, y+14, 188), LIME)
        m.finish()
    # The central light line terminates at a suspended double-sided frame.
    # Each pane gives the direction from its own approach.
    for x in (-53, 53):
        t((x-1, -985, 155), (x+1, -982, 182), STEEL)
    enamel(m, "exit", (0, -981, 137), "north", 137, 33, thickness=6)
    enamel(m, "platforms", (0, -989, 137), "south", 137, 33, thickness=2)
    for x in (-294, 0, 294):
        t((x-5, -838, 178), (x+5, -830, 202), STEEL)
        m.prop("props_c17/light_industrialbell01_on", (x, -834, 178), solid=0)
        if x:
            m.lamp((x, -834, 129), (255, 210, 160), 140, 288)
        else:
            m.lamp((0, -834, 129), NEUTRAL, 106, 251)
    for x in (-293, 293):
        m.prop("props_c17/light_domelight02_on", (x, -613, 202), solid=0)
        m.lamp((x, -618, 155), WARM, 95, 246)
    for x in (-115, 115):
        m.prop("props_c17/light_cagelight01_on", (x, -1143, 104), 90, solid=0)
        m.lamp((x, -1089, 103), PUBLIC, 80, 187)
    # Narrow tile band along the axis connecting control to the exit.
    for sign in (-1, 1):
        x = sign*78
        t((x-6, -1149, 0), (x+6, -514, .75), sides(IRON, top=RAIL_TILES))
    t((-72, -1150, 0), (72, -1074, 1), sides(IRON, top="metal/metalfloor007a"))
    m.finish()
