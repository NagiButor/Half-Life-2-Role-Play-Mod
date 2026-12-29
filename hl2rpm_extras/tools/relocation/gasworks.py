"""Gas Works, City 27. The approach is a transverse railway yard.

   N   tar towers       water tank          coke ovens
         valve walk ------ pipe bridge ---------+
         retort shed     cart road       clean linen
                                         wash house
    |    check office                    clock arch
    | => weighbridge ========= receiving yard
    |    compressor      loading house

The trench is 80 HU deep. Civilian traffic crosses under the steam main,
clear of the shunting road. Only the laundry uses a separate interior.
"""
from __future__ import annotations

from architecture import (District, BLACK, CLIP, ND, NPC_CLIP, SKY, Surface,
                          fit, sides)
from civic import enamel, rail, stairs
from doorways import portal
from pump import main as pipe
from railway import (BALLAST, BASE, BRICK, CONC, CURB, GRANITE, IRON, NAVY,
                     NEUTRAL, POST, RAIL, SLABS, STEEL, TIMBER, TRIM,
                     WARM, WHITE, ZINC)
from relief_train import relief_train


FIRE = "brick/brickwall031a"
SOOT = "brick/brickwall014a"
DAMP = "brick/brickwall037c"
CLAY = "brick/brickwall003a"
PAVERS = "brick/brickfloor001a"
WORN = "concrete/concretefloor015a"
GRIT = "concrete/concretefloor005a"
FILL = "concrete/concretefloor027a"
CORD = "concrete/concretefloor011a"
PAINT = "brick/brickwall032a"
PLATE = "metal/metalfloor007a"
ROOF = "metal/metalwall074a"
WIRE = "metal/metalfence007a"
DOOR = "metal/metaldoor001a"
PANES = "glass/glasswindow005a"
PIPES, CITY = "props_pipes/", "props_c17/"
WASTE, LOFT, JUNK = "props_wasteland/", "props_rooftop/", "props_junk/"
BAND = Surface("city27/rail/ochre", .16, .16)
W, S, E, N = -2304, -2368, 2496, 2368


def stack(m, x, y, lo, top, r, end, finish, *, structural=False, lm=24):
    """Octagonal brick course or tapered tank shoulder."""
    def ring(rad, z):
        a = int(round(.4142*rad))
        return [(x+u, y+v, z) for u, v in ((rad, a), (a, rad), (-a, rad), (-rad, a),
                                           (-rad, -a), (-a, -rad), (a, -rad), (rad, -a))]
    p, q = ring(r, lo), ring(end, top)
    edges = [[p[i-1], p[i], q[i], q[i-1]] for i in range(8)]
    brush = m.polyhedron([p, q, *edges], [finish]*10, lm)
    (m.solids if structural else m.detail).append(brush)


def mass(m, lo, hi, brick=FIRE, cap=ROOF, lm=24):
    m.structural(lo, hi, sides(brick, top=cap, bottom=ND), lm)


def strip(m, x, y, face, w, h, z, finish, thickness=4, lm=16):
    """Place a single strip against masonry, projecting into the street."""
    if face in ("south", "north"):
        a, b = sorted((y, y+(thickness if face == "north" else -thickness)))
        m.trim((x-w/2, a, z), (x+w/2, b, z+h), finish, lm)
    else:
        a, b = sorted((x, x+(thickness if face == "east" else -thickness)))
        m.trim((a, y-w/2, z), (b, y+w/2, z+h), finish, lm)


def mill_light(m, x, y, face, w=106, h=131, z=44, colour=FIRE, *, divided=True):
    """Dark metal glazing, stone water table and a soldier course head."""
    def frame(u, size, low, high, d, mat):
        a, b = (x+u, y) if face in ("south", "north") else (x, y+u)
        strip(m, a, b, face, size, high-low, z+low, mat, d)
    # A single uninterrupted face per light. Use the original dirty
    # glass and paint the centre mullion with the same steel as the lintel.
    frame(0, w, 0, h, 3, sides(IRON, **{face: Surface(PANES, .29, .29)}))
    frame(0, w+24, -8, 0, 12, GRANITE)
    frame(0, w+27, h, h+13, 9, colour)
    for d in (-1, 1):
        frame(d*(w+8)/2, 8, -1, h, 8, colour)
    if divided:
        frame(0, 4, 0, h, 7, STEEL)
        frame(0, w, h*.64, h*.64+4, 6, STEEL)


def sky(m):
    # The near city is part of the BSP. Distant stacks are full models
    # authored at 1:16, with their own sealed, inexpensive VIS cluster.
    b = m.structural
    b((W-24, S-24, 1496), (E+24, N+24, 1520), SKY, 64)
    for a, c in ((W-24, W), (E, E+24)):
        b((a, S-24, -128), (c, N+24, 1496), SKY, 64)
    for a, c in ((S-24, S), (N, N+24)):
        b((W, a, -128), (E, c, 1496), SKY, 64)
    sx, sy, sz = 4224, 0, -1664
    def p(x, y, z):
        return sx+x, sy+y, sz+z
    for a, c in ((-56, -48), (308, 316)):
        b(p(-708, -708, a), p(708, 708, c), SKY, 64)
    for a, c in ((-708, -700), (700, 708)):
        b(p(a, -708, -48), p(c, 708, 308), SKY, 64)
        b(p(-700, a, -48), p(700, c, 308), SKY, 64)
    m.entity("sky_camera", p(0, 0, 0), scale=16, fogenable=1, fogblend=1,
             fogcolor="148 163 171", fogcolor2="197 189 163", use_angles=1,
             angles="0 142 0", fogstart=1700, fogend=10700, fogmaxdensity=.92)
    for name, x, y, z, angle in (
            ("row_industrial_cluster", -448, 153, -4, 90),
            ("row_industrial_cluster", 282, 421, -10, 180),
            ("row_hill_cluster", -128, 428, -6, 180),
            ("row_res_1", -221, -312, -5, 0),
            ("row_corner_1", 93, -311, -3, 0),
            ("row_upscale", 340, -308, -4, 0),
            ("row_res_2", 315, -114, 0, 90),
            ("project_building03_skybox", -394, -263, -11, 32)):
        m.prop("props_buildings/"+name, p(x, y, z), angle, solid=0,
               disableshadows=1, disableselfshadowing=1)
    m.prop("props_radiostation/radio_antenna01_skybox", p(175, -547, 1), 128,
           solid=0, disableshadows=1, disableselfshadowing=1)


def railhead(m):
    b, t = m.structural, m.trim
    # Below-grade track, a concrete platform and the drainage stripe
    # along the coping. A working railway is separated from pedestrians.
    b((W, S, -128), (-1304, N, 0), sides(BASE, top=FILL), 32)
    b((-1304, S, -128), (-1160, N, -80), sides(top=Surface(BALLAST, .21, .21)), 24)
    b((-1160, S, -128), (-768, N, 0), sides(BASE, top=SLABS), 24)
    for x in (-1264, -1200):
        t((x-3, S, -74), (x+3, N, -66), Surface(RAIL, .25, .25, rotate=True), 32)
        t((x-3, S, -66), (x+3, N, -64), IRON, 32)
    for section in range(S+8, N-9, 26):
        t((-1282, section, -80), (-1182, section+9, -74), TIMBER, 32)
    t((-1160, S, 0), (-1137, N, 2), CURB, 32)
    t((-1107, -2071, 0), (-1101, -572, .5), BAND, 32)
    for mat, h in ((CLIP, 195), (NPC_CLIP, 196)):
        t((-1304, -2240, -80), (-1160, 2036, h), mat)
    m.finish()
    relief_train(m, "industrial")
    m.entity("info_player_start", (-1076, -1355, 4), angles="0 0 0")
    # The line dives into a crooked cutting outside the fence. The engine
    # disappears behind the bridge. This is not a second level transition.
    for start, end, wall in ((S, -2152, S+24), (2016, N, N)):
        b((-1304, start, 124), (-1160, end, 317), SOOT, 32)
        b((-1304, wall-24, -80), (-1160, wall, 124), BLACK, 32)
        for a, c in ((-1516, -1304), (-1160, -917)):
            mass(m, (a, start, 0), (c, end, 317), SOOT, GRANITE)
        t((-1528, start, 315), (-907, end, 333), GRANITE, 32)
    for y in (-2072, -566):
        for x in (-1152, -976, -792):
            t((x-5, y-5, 0), (x+5, y+5, 121), STEEL)
        t((-1152, y-3, 2), (-788, y+3, 117), sides(north=WIRE, south=WIRE))
        t((-1156, y-4, 116), (-787, y+4, 122), IRON)
        t((-1160, y-5, 0), (-768, y+5, 124), CLIP)
    # Short canopy over the relief car. Bolted braces stop below the
    # timetable so the step remains usable from either side.
    for y in (-2012, -1682, -1137, -813):
        t((-857, y-10, 0), (-837, y+10, 166), IRON)
        t((-864, y-16, 0), (-830, y+16, 23), GRANITE)
        for side, reach in ((1, 82), (-1, 243)):
            m.girder("xz", (-847, 118), (-847+side*reach, 162), y-5, y+5, 7, STEEL)
        t((-1152, y-5, 157), (-759, y+5, 166), IRON)
    t((-1168, -2048, 166), (-761, -704, 173), ZINC, 32)
    t((-1173, -2048, 158), (-1163, -704, 177), STEEL)
    for y in (-1827, -1343, -942):
        m.prop(CITY+"light_industrialbell01_on", (-978, y, 165), solid=0)
        m.lamp((-978, y, 133), WARM, 182, 391)
    m.prop(POST+"light_signal001a", (-1405, -651, 96), 180)
    m.finish()


def process_floor(m):
    b, t = m.structural, m.trim
    # Paved haul road and an inset beam scale. Twin iron runners stop
    # at the check office, away from the public path on the north side.
    for start, end, mat in ((S, -1540, GRIT), (-1540, -1170, WORN), (-1170, -780, PAVERS),
                            (-780, 548, GRIT), (548, 922, WORN), (922, N, FILL)):
        b((-768, start, -128), (E, end, 0), sides(top=Surface(mat, .3, .3)), 32)
    for y in (-1540, -1174):
        t((-763, y, 0), (2112, y+5, 1.25), CURB)
    t((-620, -1483, 0), (53, -1242, 2), IRON)
    for i in range(8):
        x = -619+i*84
        t((x, -1480, 2), (x+81, -1245, 3), PLATE)
    for y in (-1460, -1269):
        t((-620, y, 3), (53, y+7, 4), ZINC)
        t((57, y, 0), (2020, y+7, 1), STEEL)
    for a, c in ((-688, -622), (53, 119)):
        t((a, -1483, 0), (c, -1242, 2.5), GRANITE)
    # Delivery route along the west wall. A second strip leads from
    # the north door back to the platform through the valve court.
    t((58, -777, 0), (432, 543, 2), SLABS, 24)
    t((57, 556, 0), (1545, 774, 2), SLABS, 24)
    for x in (52, 427):
        t((x, -780, 0), (x+6, 547, 3), CURB)
    for y in (546, 774):
        t((51, y, 0), (1548, y+9, 3), CURB)
    # Removable sections above a narrow cable chase. No invisible step.
    for start in range(168, 1600, 120):
        t((start, -1568, 0), (start+116, -1540, 1), PLATE)
    m.finish()


def check_gate(m):
    # A walk-through passage under the glazing of the weighing office.
    # Thick wing walls stop the furnace hall from being visible at spawn.
    t = m.trim
    mass(m, (-768, -2240, 0), (-384, -1540, 287), SOOT)
    mass(m, (-768, -1170, 0), (-384, -582, 287))
    m.structural((-768, -1540, 220), (-384, -1170, 287), sides(FIRE, bottom=CONC))
    for end in (-768, -384):
        facing = "west" if end == -768 else "east"
        sign = -1 if facing == "west" else 1
        strip(m, end, -1411, facing, 1683, 18, 280, GRANITE, 14)
        strip(m, end, -1411, facing, 1683, 5, 271, SOOT, 9)
        for y, span in ((-1890, 700), (-876, 588)):
            strip(m, end, y, facing, span, 30, 0, BASE, 13)
            strip(m, end, y, facing, span+4, 6, 30, GRANITE, 16)
        for y in (-2112, -1901, -1690, -1027, -851, -687):
            mill_light(m, end, y, facing, 111, 134, 76, SOOT)
        for y, d in ((-1540, 1), (-1170, -1)):
            strip(m, end, y-13*d, facing, 39, 204, 0, BRICK, 18)
            strip(m, end, y-13*d, facing, 47, 18, 144, GRANITE, 21)
            strip(m, end, y-13*d, facing, 45, 27, 0, BASE, 21)
        board = "gw_yard" if sign < 0 else "gw_train"
        enamel(m, board, (end+sign*9, -1355, 249), facing, 200, 44, thickness=9)
        m.finish()
    # Segmental arch, laid in three courses with a keystone at the crown.
    for y, d in ((-1540, 1), (-1170, -1)):
        for u, v, lo, hi in ((0, 42, 146, 193), (42, 94, 193, 215), (94, 135, 215, 220)):
            pts = [(y+d*u, lo), (y+d*v, hi), (y+d*u, 220)]
            if hi < 220:
                pts.insert(2, (y+d*v, 220))
            m.detail.append(m.prism("yz", pts, -772, -380, SOOT))
            m.detail.append(m.prism("yz", [(y+d*u, lo), (y+d*v, hi),
                                              (y+d*v, hi+12), (y+d*u, lo+12)],
                                    -783, -369, GRANITE))
    t((-784, -1373, 207), (-368, -1337, 226), BRICK)
    for y in (-1517, -1196):
        for x in (-720, -454):
            t((x-7, y-6, 0), (x+7, y+6, 54), IRON)
            t((x-8, y-7, 35), (x+8, y+7, 44), BAND)
    # Fenced name ledger inset into the side facing the bridge.
    mill_light(m, -553, -1170, "south", 181, 55, 46, BRICK)
    t((-657, -1190, 35), (-451, -1170, 42), TIMBER)
    t((-698, -1203, 142), (-415, -1170, 151), IRON)
    m.prop(CITY+"light_domelight02_on", (-540, -1187, 142), solid=0)
    m.lamp((-538, -1220, 114), WARM, 137, 282)
    pipe(m, "x", -767, -386, -1513, 135, 8, ZINC, (-719, -528, -407))
    m.prop(PIPES+"pipeset08d_256_001a", (-571, -1531, 84))
    m.prop(CITY+"gasmeter001a", (-425, -1531, 60), 90)
    # A pitched copper roof and vented lantern cap both wings.
    for a, c in ((-2250, -1519), (-1192, -570)):
        m.detail.append(m.prism("xz", [(-788, 294), (-570, 370), (-362, 294)], a, c, ROOF))
        t((-629, a+49, 342), (-516, c-49, 399), NAVY)
        t((-638, a+41, 394), (-508, c-41, 402), ZINC)
        for x in (-631, -516):
            for z in (372, 381, 390):
                t((x-4, a+50, z), (x+4, c-50, z+3), IRON)
    t((-772, -1518, 284), (-381, -1192, 297), ZINC)
    pipe(m, "y", S, 328, -602, 329, 13, STEEL, (-1481, -1228, -432))
    # The exposed connection crosses the arch between the gables.
    for y in (-1490, -1350, -1210):
        t((-635, y-5, 297), (-568, y+5, 318), NAVY)
    m.finish()


def indicator(m, x, y, z, face):
    # Reuse the campaign clock. Its hand meshes start in the XZ
    # plane. rpm_wall_clock orients that plane on the first tick.
    dx, dy, yaw = {"south": (0, -1, 180), "west": (-1, 0, 90)}[face]
    strip(m, x, y, face, 134, 134, z-67, GRANITE, 8)
    mat = fit("city27/rail/shed_clock", 512, 512)
    strip(m, x, y, face, 123, 123, z-61.5, sides(NAVY, **{face: mat}), 11, 8)
    key = "gw_clock_"+face
    for end, size, radius, layer in (("_h", 31, 3.5, 14), ("_m", 49, 2, 17)):
        u, v = x+dx*layer, y+dy*layer
        m.entity("func_brush", (u, v, z), targetname=key+end, solidity=1, disableshadows=1,
                 disableshadowdepth=1,
                 children=[m.brush((u-radius, v-1, z-6), (u+radius, v+1, z+size), IRON, 4)])
    m.entity("rpm_wall_clock", (x+dx*24, y+dy*24, z), targetname=key, dial_yaw=yaw,
             hour_hand=key+"_h", minute_hand=key+"_m")


def clock_house(m):
    t = m.trim
    # A brick clock over the gate, facing the shift train as well as
    # the people queuing on the cobbles. Its dial follows the train.
    mass(m, (748, -777, 176), (980, -546, 468), CLAY)
    for x in (749, 954):
        for y in (-777, -570):
            t((x-7, y-7, 176), (x+32, y+32, 468), FIRE)
            t((x-11, y-10, 446), (x+36, y+36, 467), BRICK)
    indicator(m, 864, -777, 376, "south")
    indicator(m, 748, -662, 376, "west")
    for z, mat, h in ((285, BRICK, 11), (447, SOOT, 8), (466, GRANITE, 15)):
        t((737, -788, z), (991, -535, z+h), mat)
    # A hipped roof with a small beacon ventilator.
    lower = [(x, y, 481) for x, y in ((727, -798), (1001, -798), (1001, -524), (727, -524))]
    upper = [(x, y, 560) for x, y in ((830, -695), (898, -695), (898, -627), (830, -627))]
    m.detail.append(m.polyhedron([lower, upper, *[[lower[i-1], lower[i], upper[i], upper[i-1]]
                                                 for i in range(4)]], [ROOF]*6, 24))
    t((831, -694, 559), (897, -628, 620), NAVY)
    for z in (570, 582, 594, 606, 618):
        t((827, -698, z), (901, -624, z+4), ZINC)
    t((820, -705, 622), (908, -617, 630), IRON)
    stack(m, 864, -661, 630, 673, 38, 3, ZINC)
    m.finish()


def laundry(m):
    # Match both interior thresholds, height of locker-room windows and
    # the actual pitch of the three roof lights in wash.py.
    t = m.trim
    mass(m, (448, -776, 0), (1728, -296, 176))
    mass(m, (448, -296, 0), (1728, 488, 220))
    portal(m, "industrial", "wash", "south", label="laundry")
    portal(m, "industrial", "linen", "north", label="gw_linen", locked=True)
    for y, face, door in ((-776, "south", 864), (488, "north", 1344)):
        for a, b in ((448, door-66), (door+66, 1728)):
            strip(m, (a+b)/2, y, face, b-a, 33, 0, BASE, 13)
            strip(m, (a+b)/2, y, face, b-a+4, 8, 33, GRANITE, 17)
        strip(m, 1088, y, face, 1300, 14, 158, SOOT, 15)
        strip(m, 1088, y, face, 1312, 6, 172, GRANITE, 18)
    for x in (539, 695, 1043, 1197, 1425, 1584):
        mill_light(m, x, -776, "south", 102, 80, 65, CLAY)
    for x in (541, 712, 887, 1060, 1194, 1519, 1642):
        mill_light(m, x, 488, "north", 86, 103, 61, BRICK)
    for x in (460, 756, 974, 1310, 1714):
        strip(m, x, -776, "south", 24, 168, 0, BRICK, 16)
    for x, side in ((448, "west"), (1728, "east")):
        strip(m, x, -144, side, 1264, 33, 0, BASE, 12)
        strip(m, x, -144, side, 1264, 8, 33, GRANITE, 16)
        strip(m, x, -536, side, 482, 10, 163, SOOT, 12)
        for y in (-616, -409):
            mill_light(m, x, y, side, 121, 60, 92, CLAY)
        for y in (-181, 84, 347):
            mill_light(m, x, y, side, 146, 124, 62, BRICK)
            strip(m, x, y-104, side, 29, 216, 0, SOOT, 16)
    # Vents and a parapet on the low front wing.
    for a, b in ((440, 747), (981, 1735)):
        t((a, -786, 176), (b, -774, 193), CLAY)
        t((a, -790, 193), (b, -769, 199), GRANITE)
    for x in (557, 627, 1271, 1344, 1417):
        m.prop(LOFT+"roof_vent004", (x, -461, 176), solid=0)
    for y in (-288, -24, 240):
        # The masonry end caps and the glazed north elevation share
        # the same plane as the interior sawtooth. No huge box on top.
        m.detail.append(m.prism("yz", [(y, 220), (y+210, 304), (y+210, 220)],
                                448, 1728, FIRE))
        m.detail.append(m.prism("yz", [(y-5, 218), (y+215, 306), (y+215, 318), (y-5, 230)],
                                436, 1740, ZINC))
        t((450, y+210, 220), (1726, y+214, 305), sides(IRON, north=Surface(PANES, .33, .33)))
        for x in range(480, 1727, 120):
            t((x-3, y+212, 221), (x+3, y+219, 305), IRON)
        for x in (445, 1725):
            t((x, y+197, 40), (x+6, y+203, 310), STEEL)
    # The yard side is an employee door. The back canopy is long enough
    # for a laundry cart to wait in the dry without blocking that exit.
    for x, y, d, r in ((864, -776, -1, 141), (1344, 488, 1, 263)):
        a, b = sorted((y, y+d*117))
        t((x-r, a, 153), (x+r, b, 162), ZINC)
        t((x-r, a, 151), (x-r+9, b, 165), NAVY)
        t((x+r-9, a, 151), (x+r, b, 165), NAVY)
        for col in (x-r+9, x+r-9):
            v = y+d*102
            t((col-5, v-5, 0), (col+5, v+5, 154), IRON)
            t((col-8, v-8, 0), (col+8, v+8, 30), BASE)
            m.girder("yz", (v, 104), (y+d*42, 152), col-3, col+3, 5, STEEL)
        m.prop(CITY+"light_domelight01_off", (x, y+d*68, 153), solid=0)
        m.lamp((x, y+d*96, 129), WARM, 133, 335)
    m.prop(WASTE+"laundry_cart001", (1197, 546, 20), 9, kind="dynamic_override")
    m.prop(WASTE+"laundry_cart002", (1482, 548, 22), -17, kind="dynamic_override")
    # The steam connection is on the wet side of the shed.
    for y in (-22, 58):
        m.prop(CITY+"gasmeterpipes001a", (433, y, 76), 180)
    m.finish()
    clock_house(m)


def tanks(m):
    # Former tar separators and the taller water reservoir in a single
    # fenced yard. Noticeably different silhouettes guide the return walk.
    t = m.trim
    for x, y in ((-166, 1479), (114, 1728), (115, 1239)):
        stack(m, x, y, 0, 37, 125, 125, BASE)
        stack(m, x, y, 37, 426, 111, 96, SOOT)
        stack(m, x, y, 421, 444, 107, 123, BRICK)
        stack(m, x, y, 444, 621, 122, 122, FIRE)
        stack(m, x, y, 620, 640, 126, 135, GRANITE)
        stack(m, x, y, 640, 744, 135, 46, ROOF)
        stack(m, x, y, 744, 807, 36, 36, NAVY)
        stack(m, x, y, 807, 851, 49, 4, ZINC)
        for h in (108, 274, 454, 567):
            r = 125 if h > 400 else 107
            stack(m, x, y, h, h+8, r, r, IRON)
        for dx in (-45, 45):
            t((x+dx-4, y-111, 28), (x+dx+4, y-104, 428), STEEL)
        for z in (128, 273):
            mill_light(m, x, y-110, "south", 38, 80, z, BRICK, divided=False)
        m.finish()
    # The water tower has a stepped lantern and four pairs of high
    # windows. The small access hut behind the gate is its human scale.
    x, y = 562, 1418
    for bottom, top, r, end, colour in (
            (0, 76, 234, 227, BASE), (76, 105, 229, 219, GRANITE),
            (105, 497, 220, 167, FIRE), (497, 685, 167, 164, CLAY),
            (685, 716, 178, 228, BRICK), (716, 744, 229, 233, GRANITE),
            (744, 958, 229, 229, FIRE), (958, 984, 238, 250, SOOT),
            (984, 995, 252, 252, ZINC), (995, 1137, 249, 92, ROOF),
            (1137, 1210, 81, 81, STEEL), (1210, 1224, 88, 88, ZINC),
            (1224, 1306, 88, 6, NAVY)):
        stack(m, x, y, bottom, top, r, end, colour, structural=bottom == 0)
    for dx in (-50, 0, 50):
        mill_light(m, x+dx, y-229, "south", 29, 121, 792, SOOT, divided=False)
        mill_light(m, x-229, y+dx, "west", 29, 121, 792, SOOT, divided=False)
        mill_light(m, x+229, y+dx, "east", 29, 121, 792, SOOT, divided=False)
    for dx in (-58, 58):
        m.girder("yz", (y-218, 101), (y-164, 676), x+dx-12, x+dx+12, 18, BRICK)
    t((x-64, y-234, 0), (x+64, y-194, 179), SOOT)
    t((x-52, y-238, 2), (x+52, y-234, 120), sides(IRON, south=fit(DOOR)))
    enamel(m, "fill", (x, y-241, 144), "south", 85, 21, thickness=7)
    t((x-79, y-265, 176), (x+79, y-184, 190), GRANITE)
    t((x-2, y-2, 1306), (x+2, y+2, 1371), IRON)
    m.finish()


def boiler_bank(m):
    # Sealed retort houses form the backdrop behind the railway. The
    # building heights change where the charging stage starts.
    t = m.trim
    mass(m, (W, S, 0), (-1544, -168, 478), DAMP)
    mass(m, (W, -168, 0), (-1486, 2170, 646), FIRE)
    for end, low, high, base in ((-1544, S, -168, 478), (-1486, -168, 2170, 646)):
        strip(m, end, (low+high)/2, "east", high-low, 24, base-16, CONC, 26, 32)
        strip(m, end, (low+high)/2, "east", high-low, 35, 139, SOOT, 10, 32)
        for y in range(low+124, high-70, 248):
            mill_light(m, end, y, "east", 157, 136, 242, SOOT)
            strip(m, end, y-110, "east", 31, base-15, 0, BRICK, 22, 32)
        m.finish()
    # One battery of flues, with their inspection bands on the courses.
    for x, y, h in ((-1936, -1849, 1064), (-1936, -816, 1321), (2195, 2012, 1290)):
        stack(m, x, y, 430, h, 121, 64, CLAY, lm=48)
        stack(m, x, y, h, h+24, 81, 81, BRICK)
        stack(m, x, y, h+24, h+41, 71, 67, ZINC)
        for u in (.46, .71, .89):
            z = int(430+(h-430)*u)
            r = round(125-57*u)
            stack(m, x, y, z, z+12, r, r-1, SOOT)
    mass(m, (-851, -581, 0), (-303, 904, 466), DAMP)
    for z in (70, 272):
        for y in (-423, -143, 137, 417, 697):
            mill_light(m, -303, y, "east", 146, 122, z, BRICK)
    for y in (-565, -285, -5, 275, 555, 835):
        strip(m, -303, y, "east", 31, 473, 0, FIRE, 24)
    strip(m, -303, 162, "east", 1494, 23, 215, SOOT, 16)
    strip(m, -303, 162, "east", 1501, 26, 451, CONC, 29)
    for y in (-195, 379, 665):
        m.prop(WASTE+"chimneypipe01a", (-419, y, 576), solid=0)
    m.prop(WASTE+"horizontalcoolingtank04", (-630, 57, 528), 90, solid=0)
    # A strip of ground separates each closed section from the sky
    # wall, out of reach behind the line of sight breaks.
    mass(m, (-871, 2096, 0), (1496, N, 405), SOOT)
    mass(m, (1496, 1226, 0), (E, N, 484), DAMP)
    for x in (1612, 1872, 2132, 2392):
        mill_light(m, x, 1226, "south", 176, 169, 196, FIRE)
    for x in (1718, 2285):
        m.prop(WASTE+"coolingtank02", (x, 1648, 685), solid=0)
    m.finish()


def stores(m):
    # South coal receipt building and the vehicle gate at the end
    # of the weigh road. Three deep, dark roll-up doors sit under
    # a rail for the chain hoist. A single bay is being unloaded.
    t = m.trim
    mass(m, (-384, S, 0), (1834, -1872, 326), BRICK)
    strip(m, 725, -1872, "north", 2224, 34, 0, BASE, 9)
    strip(m, 725, -1872, "north", 2240, 22, 312, GRANITE, 16)
    for x in (-246, 38, 345, 712, 1079, 1384, 1664):
        mill_light(m, x, -1872, "north", 167, 67, 222, SOOT)
    for x in (345, 712, 1079):
        t((x-116, -1872, 0), (x+116, -1842, 186), SOOT)
        for d in (-1, 1):
            u = x+d*105
            t((u-8, -1843, 0), (u+8, -1827, 187), BRICK)
            t((u-11, -1844, 0), (u+11, -1822, 34), BASE)
            t((u-7, -1825, 24), (u+7, -1821, 30), BAND)
        t((x-97, -1843, 1), (x+97, -1839, 170), sides(IRON, north=Surface(ZINC, .18, .13)))
        for z in range(20, 163, 36):
            t((x-96, -1840, z), (x+96, -1836, z+2), STEEL)
        t((x-125, -1871, 182), (x+125, -1824, 192), BASE)
        t((x-5, -1848, 188), (x+5, -1735, 203), IRON)
        m.girder("yz", (-1868, 240), (-1750, 203), x-2, x+2, 4, IRON)
        m.prop(CITY+"light_cagelight01_on", (x+142, -1868, 155), 90, solid=0)
        m.lamp((x+141, -1827, 139), WARM, 92, 311)
    # The east boundary is in two parts with an actual recess for a
    # freight gate. The path along the dry side ends in the boiler court.
    mass(m, (2064, S, 0), (E, -1536, 377), FIRE)
    mass(m, (2096, -1164, 0), (E, 1226, 423), SOOT)
    mass(m, (1834, S, 0), (2064, -1872, 273), DAMP)
    mass(m, (2272, -1536, 0), (E, -1164, 227), IRON)
    for y in (-1441, -1255):
        t((2253, y-92, 0), (2272, y+92, 227), NAVY)
        for z in (31, 201):
            t((2242, y-92, z), (2253, y+92, z+9), STEEL)
        m.girder("yz", (y-80, 39), (y+80, 201), 2245, 2254, 9, STEEL)
    for y in range(-1044, 1164, 268):
        strip(m, 2096, y-98, "west", 29, 409, 0, CLAY, 19)
        mill_light(m, 2096, y, "west", 132, 185, 148, FIRE)
    for z in (116, 346, 412):
        strip(m, 2096, 31, "west", 2394, 19, z, BRICK, 24, 32)
    pipe(m, "y", -1160, 1150, 2062, 71, 14, ZINC, (-995, -613, -231, 161, 565, 967))
    for y in (-728, -248, 232, 712):
        t((2019, y-21, 0), (2096, y+21, 60), BASE)
    m.finish()


def barrier(m, start, end, y):
    t = m.trim
    n = (end-start+181)//182
    for i in range(n+1):
        x = round(start+(end-start)*i/n)
        t((x-5, y-5, 0), (x+5, y+5, 160), STEEL)
        t((x-8, y-8, 0), (x+8, y+8, 19), BASE)
        m.girder("yz", (y, 146), (y-22, 171), x-3, x+3, 4, STEEL)
    t((start, y-2, 0), (end, y+2, 147), sides(south=WIRE, north=WIRE))
    t((start, y-4, 144), (end, y+4, 152), IRON)
    for z, off in ((159, -11), (169, -21)):
        t((start, y+off, z), (end, y+off+1, z+1), IRON, 32)
    t((start, y-9, 0), (end, y+9, 182), CLIP)


def steam(m):
    t = m.trim
    # Back road. Both posts are outside the paving. Large north-south
    # lines feed the retorts. The two narrower ones feed the laundry.
    barrier(m, -931, 1540, 1018)
    barrier(m, 1544, 2100, 1018)
    for x in (-184, 363):
        t((x-21, 135, 0), (x+21, 189, 37), BASE)
        t((x-8, 145, 37), (x+8, 180, 206), IRON)
        t((x-11, 131, 196), (x+11, 194, 215), STEEL)
        for d in (-1, 1):
            m.girder("xz", (x, 132), (x+71*d, 207), 161, 165, 8, IRON)
    for h, y, r in ((232, 156, 14), (225, 197, 7)):
        pipe(m, "x", -303, 464, y, h, r, ZINC, (-260, -132, 147, 331))
    t((-303, 135, 205), (450, 211, 215), STEEL)
    pipe(m, "y", 757, 1395, -144, 246, 23, NAVY, (829, 1080))
    pipe(m, "x", -308, 1732, 767, 246, 24, ZINC, (-214, 151, 582, 1016, 1450, 1670))
    for x in (-211, 583, 1576):
        t((x-27, 806, 0), (x+27, 851, 36), BASE)
        t((x-9, 820, 36), (x+9, 837, 211), STEEL)
        t((x-11, 724, 205), (x+11, 861, 224), IRON)
        m.girder("yz", (831, 137), (741, 206), x-5, x+5, 9, IRON)
    # Fan-shaped valve fan-out in the closed corner. The larger
    # cylinders are supported by the original steel cradle models.
    for x in (1658, 1904):
        m.prop(WASTE+"coolingtank01", (x, 909, 100))
    for y in (849, 936):
        pipe(m, "x", 1550, 2096, y, 119, 10, STEEL, (1596, 1850, 2032))
    t((1709, 746, 0), (1755, 790, 246), ZINC)
    # A walkable plinth gives the valve watch a view back to both doors.
    m.structural((-78, 856, 0), (447, 1010, 36), BASE)
    t((-84, 853, 36), (449, 1011, 39), CORD)
    stairs(m, "y", 791, 853, 125, 267, 0, 39, 5)
    for a, c in ((-70, 119), (273, 439)):
        rail(m, "x", a, c, 862, 39, posts=3, wood=False)
    for x in (4, 47, 346):
        m.prop(PIPES+"valve002", (x, 976, 39))
        pipe(m, "y", 967, 1196, x, 70, 7, ZINC, (1052,))
    m.entity("ambient_generic", (318, 937, 98), message="ambient/gas/steam_loop1.wav",
             health=4, pitch=83, pitchstart=83, radius=688, spawnflags=0)
    m.finish()


def receiving(m):
    # Steel guide and weigh head. Leave the walkway through the arch
    # and the window at the rear open. The toe of the scale is at y=-1242.
    t = m.trim
    t((-306, -1150, 0), (-201, -1081, 11), BASE)
    t((-296, -1142, 11), (-217, -1088, 37), NAVY)
    t((-301, -1146, 37), (-212, -1084, 42), TIMBER)
    for x in (-288, -229):
        t((x-4, -1112, 41), (x+4, -1104, 89), STEEL)
    t((-313, -1116, 62), (-199, -1101, 69), IRON)
    t((-295, -1118, 64), (-224, -1115, 67), WHITE)
    t((-287, -1122, 59), (-275, -1098, 72), ZINC)
    m.prop("props_lab/clipboard", (-245, -1132, 43), -8, kind="dynamic_override", solid=0)
    m.prop("props_silo/handtruck", (-338, -931, 0), -91, kind="dynamic_override")
    # It is the side of the office, not a free-floating waypoint.
    enamel(m, "gw_clothes", (-361, -1060, 167), "east", 155, 37, thickness=24)
    enamel(m, "gw_west", (-363, -690, 144), "east", 125, 28, thickness=21)
    # Only the two pallets in the active bay have been moved into the
    # street. Leave an open apron along the crank and both other doors.
    for x in (602, 679, 757):
        m.prop(JUNK+"wood_pallet001a", (x, -1774, 5), kind="dynamic_override")
        for y in (-1794, -1752):
            m.prop(JUNK+"wood_crate001a", (x, y, 29.7), kind="physics", spawnflags=1)
    for x, y, a in ((872, -1756, 4), (931, -1733, -5)):
        m.prop("props_borealis/bluebarrel001", (x, y, 25), a, kind="physics", spawnflags=1)
    # The notice sits beside the unloading point away from the goods.
    m.entity("infodecal", (147, -1871, 93), texture="decals/decal_signfire001a")
    m.entity("infodecal", (691, -777, 68), texture="decals/decal_posters001a")
    for x, y, a in ((1010, -989, -5), (1658, -998, 7)):
        m.prop(CITY+"concrete_barrier001a", (x, y, 0), a+90, kind="dynamic_override")
    m.finish()


def electric(m):
    t = m.trim
    # A pair of low-tension wires spans the road over the scale. Each
    # end is supported on an insulator projecting from real masonry.
    for row, points in enumerate((((-747, -1186, 213), (-748, -1517, 213)),
                                  ((-326, -1051, 282), (588, -804, 224), (749, -791, 242)),
                                  ((-273, 831, 373), (1326, 528, 295), (2074, 886, 344)))):
        for i, (x, y, z) in enumerate(points):
            key = f"gw_wire{row}_"
            nxt = key+str(i+1) if i+1 < len(points) else ""
            m.entity("move_rope" if nxt else "keyframe_rope", (x, y, z), targetname=key+str(i),
                     NextKey=nxt, Slack=9, Type=0, Subdiv=3, RopeMaterial="cable/cable",
                     Width=1.7, TextureScale=1, Collide=0)
            t((x-3, y-3, z-16), (x+3, y+3, z+8), IRON)
            for h in (z-9, z-4):
                t((x-5, y-5, h), (x+5, y+5, h+2), WHITE)
    t((-380, -1056, 263), (-318, -1046, 269), IRON)
    t((581, -809, 179), (595, -771, 212), IRON)
    t((1319, 471, 212), (1333, 535, 285), STEEL)
    t((-292, 826, 351), (-267, 836, 362), IRON)
    t((2069, 882, 326), (2096, 892, 332), IRON)
    t((745, -796, 224), (754, -762, 231), STEEL)
    # Warm pools along the two walking routes, colder light around
    # the elevated stopcocks. The municipal standards face the road.
    for x, y, angle, u, v in ((-103, -1586, 0, -103, -1487),
                               (1407, -1614, 0, 1407, -1516),
                               (489, 796, 180, 489, 697),
                               (1942, 164, 90, 1843, 164)):
        m.prop(CITY+"lamppost03a_on", (x, y, 0), angle, solid=0)
        t((x-9, y-9, 0), (x+9, y+9, 312), CLIP)
        m.lamp((u, v, 389), NEUTRAL, 602, 825)
    for x, y, ang, dx, dy in ((-382, -882, 0, 42, 0), (446, -365, 180, -45, 0),
                               (-300, 279, 0, 49, 0), (821, 490, 90, 0, 44),
                               (1729, 107, 0, 42, 0), (493, -778, 270, 0, -42)):
        m.prop(CITY+"light_cagelight01_on", (x+dx*.1, y+dy*.1, 140), ang, solid=0)
        m.lamp((x+dx, y+dy, 124), WARM, 132, 345)
    m.finish()


def services(m):
    m.entity("light_environment", (-118, -998, 321), angles="0 142 0", pitch=-47,
             _light="255 226 181 552", _ambient="170 196 231 137", _lightHDR="-1 -1 -1 1",
             _ambientHDR="-1 -1 -1 1", _lightscaleHDR=1, _AmbientScaleHDR=1, SunSpreadAngle=3)
    m.entity("env_tonemap_controller", (82, 132, 214), targetname="city_tone")
    m.entity("env_fog_controller", (90, -244, 146), fogenable=1, fogstart=787, fogend=5130,
             fogmaxdensity=.61, fogcolor="148 163 171", fogcolor2="197 189 163",
             use_angles=1, angles="0 142 0", farz=7616, spawnflags=1)
    m.entity("env_soundscape", (-1014, -1347, 71), radius=523, soundscape="d1_trainstation.QuietCourtyard")
    m.entity("env_soundscape", (419, -1040, 72), radius=4320, soundscape="d1_trainstation.QuietCourtyard")
    m.entity("ambient_generic", (-214, 47, 112), health=5, radius=1200, pitch=87, pitchstart=87,
             message="ambient/machines/courtyard_mach_loop.wav", spawnflags=0)
    for x, y in ((-1017, -1368), (-547, -1355), (19, -1070), (839, -996),
                 (1506, -1409), (1906, -15), (112, 168), (1366, 724), (215, 825)):
        m.entity("env_cubemap", (x, y, 80), cubemapsize=0)
    # Nodes are on the two shoulders of the road so a patrol can go
    # around a stopped wagon and the player can pass a worker.
    for y in (-1962, -1712, -1480, -1285, -1054, -813, -640):
        m.node(-933, y, 6)
    m.node(-1084, -1356, 6)
    for x in (-812, -600, -393, -175, 102, 349, 633, 925, 1190, 1466, 1750, 1997, 2186):
        m.node(x, -1354, 8)
    for x in (-266, 16, 277, 531, 789, 1027, 1279, 1513, 1749, 1988):
        m.node(x, -1633, 6)
    for x in (-114, 148, 392, 617, 888, 1158, 1390, 1628, 1888):
        m.node(x, -1082, 6)
    for x in (-248, -39, 165, 352, 547, 706, 865, 1108, 1353, 1571, 1813):
        m.node(x, -893, 6)
    for y in (-673, -418, -174, 17, 275, 488):
        for x in (-111, 197, 1887):
            m.node(x, y, 7)
    for y in (620, 758):
        for x in (-198, 3, 193, 395, 650, 898, 1096, 1349, 1533, 1786, 1982):
            m.node(x, y, 7)
    for x in (62, 195, 319):
        m.node(x, 913, 45)
    m.node(194, 821, 28)


def gasworks():
    m = District("sky_day01_04")
    sky(m)
    railhead(m)
    process_floor(m)
    boiler_bank(m)
    check_gate(m)
    laundry(m)
    tanks(m)
    steam(m)
    stores(m)
    receiving(m)
    electric(m)
    services(m)
    return m
