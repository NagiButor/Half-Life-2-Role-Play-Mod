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
                          TRIGGER, fit, fitted_panel, out, sides)
from civic import INVISIBLE, enamel, rail, stairs
from doorways import portal
from freight_fields import freight_fields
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


def mill_light(m, x, y, face, w=106, h=131, z=44, colour=FIRE, *, divided=True, glazed=False):
    """Dark metal glazing, stone water table and a soldier course head."""
    def frame(u, size, low, high, d, mat):
        a, b = (x+u, y) if face in ("south", "north") else (x, y+u)
        strip(m, a, b, face, size, high-low, z+low, mat, d)
    # Two window systems. The older iron units on the coal side have
    # stone jambs, putty bars and a projecting sill. The repaired bays
    # use the narrower painted frames still in service in the city.
    if glazed:
        frame(0, w, 0, h, 2, IRON)
        for s in (-1, 1):
            pane = fitted_panel("glass/glasswindow010b" if s < 0 else "glass/glasswindow010c")
            frame(s*w/4, w/2-2, 1, h-1, 3, sides(ND, **{face: pane}))
    else:
        bays = max(1, round(w/86))
        rows = max(1, round(h/54))
        glass = fit(PANES, 256, 128, bays, rows)
        frame(0, w, 0, h, 3, sides(IRON, **{face: glass}))
    frame(0, w+22, -7, 0, 12, GRANITE)
    frame(0, w+27, h, h+13, 9, colour)
    for d in (-1, 1):
        frame(d*(w+8)/2, 8, -1, h, 8, colour)
    if divided:
        frame(0, 4, 0, h, 7, STEEL)
        if not glazed:
            bar = round(h*2/3)
            frame(0, w, bar, bar+4, 6, STEEL)


def sky(m):
    # The near city is part of the BSP. Distant stacks are full models
    # authored at 1:16, with their own sealed, inexpensive VIS cluster.
    b = m.structural
    b((W-24, S-24, 1496), (E, N+24, 1520), SKY, 64)
    b((W-24, S-24, -128), (W, N+24, 1496), SKY, 64)
    for a, c in ((S-24, S), (N, N+24)):
        b((W, a, -128), (E, c, 1496), SKY, 64)
    sx, sy, sz = 4224, 0, -1664
    def p(x, y, z):
        return sx+x, sy+y, sz+z
    for a, c in ((-56, -48), (308, 316)):
        b(p(-1152, -1152, a), p(1152, 1152, c), SKY, 64)
    for a, c in ((-1152, -1144), (1144, 1152)):
        b(p(a, -1152, -48), p(c, 1152, 308), SKY, 64)
        b(p(-1144, a, -48), p(1144, c, 308), SKY, 64)
    m.entity("sky_camera", p(0, 0, 0), scale=16, fogenable=1, fogblend=1,
             fogcolor="148 163 171", fogcolor2="197 189 163", use_angles=1,
             angles="0 142 0", fogstart=1700, fogend=10700, fogmaxdensity=.92)
    for name, x, y, z, angle in (
            ("row_industrial_cluster", -448, 153, -4, 90),
            ("row_industrial_cluster", 345, 862, -8, 180),
            ("row_hill_cluster", -128, 428, -6, 180),
            ("row_res_1", -221, -312, -5, 0),
            ("row_corner_1", 61, -382, -4, 0),
            ("row_upscale", 234, -658, -5, 0),
            ("row_res_2", 924, -115, -7, 90),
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
    t((-1160, -2152, 0), (-1137, 2016, 2), CURB, 32)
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
        t((-1528, start, 317), (-907, end, 333), GRANITE, 32)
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
        # The east elevation returns against the stores at y=-1872.
        # Cut both the drip mould and the plinth at that brick return.
        start, stop = (-2252.5 if sign < 0 else -1872), -569.5
        strip(m, end, (start+stop)/2, facing, stop-start, 18, 280, GRANITE, 14)
        strip(m, end, (start+stop)/2, facing, stop-start, 5, 271, SOOT, 9)
        for a, b in ((-2240 if sign < 0 else -1872, -1540), (-1170, -582)):
            strip(m, end, (a+b)/2, facing, b-a, 30, 0, BASE, 13)
            strip(m, end, (a+b)/2, facing, b-a, 6, 30, GRANITE, 16)
        for y in (-2112, -1901, -1690, -1027, -851, -687):
            if y-69 >= start:
                mill_light(m, end, y, facing, 111, 134, 76, SOOT, glazed=True)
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
    for end, size, radius, layer in (("_h", 31, 3.5, 15), ("_m", 49, 2, 21)):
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
        mill_light(m, x, -776, "south", 102, 80, 65, CLAY, glazed=True)
    for x in (541, 712, 887, 1060, 1194, 1519, 1642):
        mill_light(m, x, 488, "north", 86, 103, 61, BRICK, glazed=True)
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
            r = 125 if h > 400 else 113 if h < 180 else 108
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
    t((x-52, y-238, 2), (x+52, y-234, 120), sides(IRON, south=fitted_panel(DOOR)))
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
            if (y, z) != (-143, 70):
                mill_light(m, -303, y, "east", 146, 122, z, BRICK, glazed=z == 70)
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


def quench_bay(m):
    """Two chutes and one empty iron tub beneath the retort house.

    Chute two is bare. The floor track runs towards the crane, not
    across the NPC lane at x=-111. The roof hangs from the brick piers.
    """
    t = m.trim
    roof = [(-303, 187), (-148, 157), (-148, 163), (-303, 193)]
    m.detail.append(m.prism("xz", roof, -307, 18, Surface(ROOF, .3, .26, align=True)))
    t((-150, -309, 151), (-145, 20, 164), ZINC)
    for y in (-285, -5):
        t((-279, y-7, 97), (-275, y+7, 182), STEEL)
        m.girder("xz", (-278, 176), (-149, 153), y-4, y+4, 8, IRON)
        m.girder("xz", (-276, 106), (-179, 158), y-3, y+3, 6, STEEL)
    for y in (-238, -145, -52):
        m.girder("xz", (-302, 194), (-149, 164), y-1, y+1, 2, ZINC)
    # The closed slide gates sit just above the trolley rims. Short
    # sloping aprons and cheeks guide the drop away from the brickwork.
    t((-301, -264, 0), (-275, -26, 48), SOOT)
    t((-303, -265, 45), (-271, -25, 51), GRANITE)
    for y in (-195, -95):
        t((-303, y-36, 51), (-277, y+36, 117), IRON)
        t((-277, y-28, 56), (-274, y+28, 106), STEEL)
        t((-274, y-3, 85), (-271, y+3, 147), ZINC)
        t((-277, y-34, 83), (-269, y+34, 88), IRON)
        t((-279, y-13, 119), (-266, y+13, 130), NAVY)
        m.girder("xz", (-275, 57), (-232, 47), y-27, y+27, 4, IRON)
        for v in (y-27, y+25):
            m.detail.append(m.prism("xz", [(-277, 55), (-232, 45), (-232, 54),
                                           (-277, 73)], v, v+2, STEEL))
        t((-240, y-33, 0), (-234, y+33, 5), IRON)
    # Number two's track shows where the missing cart would park.
    for y in (-114, -76):
        t((-234, y-1, 0), (-149, y+1, 2), IRON)
    drain = Surface("metal/metalgrate017a", fit=(128, 32), rotate=True)
    t((-186, -252, 0), (-166, -38, 1), IRON)
    for y in (-250, -197, -144, -91):
        t((-184, y, 1), (-168, y+51, 1.5), sides(IRON, top=drain), 8)
    # A knock-off tap passes over the wet side of the trough.
    pipe(m, "x", -303, -203, -250, 93, 4, ZINC, (-277, -224))
    t((-207, -254, 78), (-199, -246, 97), STEEL)
    m.prop(JUNK+"metalbucket01a", (-205, -250, 9), -13, kind="physics", spawnflags=1)
    m.prop(WASTE+"laundry_cart002", (-210, -194, 22), 4, kind="dynamic_override", solid=6)
    m.entity("infodecal", (-211, -88, 0), texture="decals/decalstain010a")
    m.entity("infodecal", (-197, -247, 0), texture="decals/decalstain009a")
    m.entity("infodecal", (-143, -75, 0), texture="decals/decalstain003a")
    m.prop(CITY+"light_industrialbell01_on", (-222, -144, 167), solid=0)
    m.lamp((-222, -144, 138), WARM, 93, 243)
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
    field_gate(m)
    for y in range(-1044, 1164, 268):
        strip(m, 2096, y-98, "west", 29, 409, 0, CLAY, 19)
        mill_light(m, 2096, y, "west", 132, 185, 148, FIRE, glazed=y > 0)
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


def freight_control(m):
    """Only the guards used the steel walk across the entrance.

    The old hoist is cut off by a newer vehicle barrier. It leaves
    a clear, low opening against the dark freight doors. The public
    washhouse is the much lighter, taller corner on the left.
    """
    t = m.trim
    # The weigh road passes under the occupied brick bridge. Lintels
    # anchor in both wings and the balcony cantilevers off its face.
    m.structural((2118, -1536, 226), (E, -1164, 383), sides(CLAY, top=ROOF, bottom=GRIT), 24)
    for z, h, mat in ((215, 11, IRON), (226, 9, GRANITE), (373, 24, BRICK),
                      (397, 7, GRANITE)):
        t((2100, -1548, z), (2267, -1155, z+h), mat)
    for y in (-1543, -1157):
        t((2083, y-18, 0), (2147, y+18, 380), FIRE)
        t((2072, y-23, 0), (2154, y+23, 58), BASE)
        t((2074, y-22, 58), (2150, y+22, 63), GRANITE)
    for y in (-1461, -1239):
        mill_light(m, 2118, y, "west", 83, 95, 260, SOOT, glazed=True)
    strip(m, 2118, -1350, "west", 82, 114, 233, sides(IRON, west=fitted_panel(DOOR)), 3)
    m.entity("infodecal", (2241, -1535, 95), texture="decals/decalsigndanger001e")
    # A light steel gallery on the clean side of the loading doors.
    t((2040, -1522, 222), (2102, -1178, 232), PLATE)
    for z in (229, 248, 270):
        t((2039, -1525, z), (2043, -1176, z+3), NAVY)
    for y in (-1522, -1413, -1292, -1178):
        t((2038, y-2, 222), (2044, y+2, 273), NAVY)
        t((2039, y-3, 213), (2118, y+3, 222), STEEL)
        if y in (-1522, -1178):
            m.girder("xz", (2047, 214), (2094, 152), y-3, y+3, 8, IRON)
            t((2042, y-2, 270), (2117, y+2, 273), NAVY)
    # Keep the relay mast visible above the westward steam lines.
    t((2152, -1491, 383), (2188, -1455, 419), GRANITE)
    t((2166, -1477, 417), (2174, -1469, 628), STEEL)
    for z in (538, 583):
        t((2166, -1544, z), (2174, -1401, z+6), STEEL)
        for y in (-1539, -1410):
            t((2168, y-2, z-13), (2172, y+2, z+19), IRON)
    m.prop(WASTE+"speakercluster01a", (2153, -1473, 476), 180, solid=0)
    t((2067, -1364, 214), (2079, -1341, 222), STEEL)
    m.prop("props_combine/combinecamera001", (2058, -1353, 206), 180,
           kind="dynamic_override", solid=0)
    m.prop(CITY+"light_industrialbell01_on", (2140, -1455, 215), solid=0)
    m.lamp((2140, -1455, 185), NEUTRAL, 247, 424)
    # The booth sits on the south shoulder, its sightline to the gate
    # is clear of the stopped lorry. The arm was lowered after it.
    m.prop("props_combine/combine_booth_short01a", (2059, -1655, 0), 180)
    t((1906, -1532, 0), (1944, -1490, 78), NAVY)
    t((1902, -1536, 0), (1948, -1486, 9), IRON)
    t((1901, -1537, 72), (1949, -1485, 82), ZINC)
    arm = [m.brush((1919, -1517, 60), (1931, -1197, 69), WHITE)]
    for y in range(-1471, -1196, 48):
        arm.append(m.brush((1918, y, 59), (1932, y+22, 70), BAND))
    m.entity("func_door_rotating", (1925, -1517, 64), targetname="sw_barrier",
             children=arm, speed=42, distance=82, wait=-1, dmg=0, spawnflags=16+32+64+512)
    t((1917, -1213, 0), (1933, -1200, 60), STEEL)
    t((1913, -1218, 0), (1937, -1195, 16), BASE)
    # A flat maintenance roof connected to the brick pier, separated
    # from the pitched intake shed by a covered air gap.
    t((2058, -1610, 377), (E-10, -1545, 388), GRANITE)
    m.finish()



def field_gate(m):
    """The weighbridge still works after the east loading bay was barred.

    Leave an 88 HU wicket on the axis of the entrance. The side leaves
    run away from the pedestrian path only when customs accepts the load.
    Their runners are out on the exterior wall, clear of the arm.
    """
    t = m.trim
    b = m.brush
    for low, high, yaw in ((-1536, -1394, -90), (-1306, -1164, 90)):
        panel = [b((2516, low, 3), (2523, high, 208), NAVY)]
        for y in (low, high-9):
            panel.append(b((2514, y, 3), (2525, y+9, 212), STEEL))
        for z in (8, 190):
            panel.append(b((2513, low, z), (2526, high, z+9), IRON))
        panel.append(b((2514, low+9, 87), (2525, high-9, 98), BAND))
        m.entity("func_door", targetname="sw_freight", children=panel,
                 speed=47, movedir=f"0 {yaw} 0", lip=4, wait=-1, dmg=0, spawnflags=32)
    # Steel strip at the sill hides the change from concrete to gravel.
    t((2474, -1536, 0), (2526, -1164, 3), IRON)
    # The truck leaves hang outside the jamb. Rebate the posts and lintel
    # across this gap or a ribbon of direct sun cuts across the inside face.
    for y in (-1536, -1181):
        t((2474, y, 3), (E+12, y+17, 212), STEEL)
        t((2470, y, 3), (2474, y+17, 210), IRON)
    t((2466, -1536, 212), (E, -1164, 226), IRON)
    t((E, -1696, 212), (2533, -1004, 222), STEEL)
    t((E, -1536, 222), (E+12, -1164, 226), STEEL)
    t((2509, -1536, 201), (2513, -1164, 212), STEEL)
    for y in (-1683, -1547, -1153, -1017):
        t((E, y-5, 222), (2535, y+5, 249), IRON)
    for y in (-1462, -1350, -1238):
        mill_light(m, E, y, "east", 73, 89, 266, FIRE, glazed=True)
    strip(m, E, -1350, "east", 372, 14, 373, GRANITE, 19, 24)
    # An old red-brick wall, newer high boiler house and boiler galleries
    # with mismatched panes. Follow the existing roof changes at both ends.
    for lo, hi, top, brick, count in ((S, -1536, 377, SOOT, 3),
                                      (-1164, 1226, 423, FIRE, 9),
                                      (1226, N, 484, SOOT, 4)):
        span = hi-lo
        centre = (lo+hi)/2
        strip(m, E, centre, "east", span, 45, -11, BASE, 10, 24)
        strip(m, E, centre, "east", span, 18, top-18, BRICK, 15, 24)
        t((E-10, lo, top), (E+19, hi, top+6), GRANITE, 24)
        for n in range(count):
            y = round(lo+(n+.5)*span/count)
            if (n == 0 and lo == -1164) or (n == count-1 and hi == -1536):
                continue
            mill_light(m, E, y, "east", 147, 157, top-239, brick, glazed=lo < 0)
            strip(m, E, round(y-span/count/2)+12, "east", 23, top-52, 34, brick, 16, 24)
    # Clearance lights on the return side, just above the roller stop.
    # The drawbar is on the plant side, no duplicate switch.
    for y in (-1573, -1127):
        m.prop(CITY+"light_cagelight01_on", (E+2, y, 258), 0, solid=0)
        m.lamp((E+40, y, 255), WARM, 145, 334)
    m.finish()


def coal_bridge(m):
    """The loading crane reaches from bay three to the haul lane.

    Its hook hangs over the bed, not the footpath. Both sides of
    the scales are walkable. Access along the north curb stays clear.
    """
    t = m.trim
    # One forward-control flatbed. Its axle lines up with the weigh
    # road, and the narrow tail points back towards the weigh hut.
    m.prop("props_vehicles/truck001a", (1327, -1355, 60))
    for y, side in ((-1682, 1), (-1209, -1)):
        for x in (1145, 1417):
            t((x-18, y-17, 0), (x+18, y+17, 28), BASE)
            t((x-13, y-14, 28), (x+13, y+14, 33), IRON)
            for dx in (-6, 6):
                t((x+dx-2, y-7, 33), (x+dx+2, y+7, 224), STEEL)
            t((x-7, y-2, 33), (x+7, y+2, 224), STEEL)
            for z in (41, 65):
                t((x-9, y-8, z), (x+9, y+8, z+8), BAND)
            m.girder("yz", (y, 153), (y+side*68, 227), x-3, x+3, 7, STEEL)
            m.girder("xz", (x, 178), (x+(44 if x < 1281 else -44), 224), y-4, y+4, 6, STEEL)
        t((1123, y-12, 222), (1439, y+12, 238), IRON)
        t((1121, y-14, 238), (1441, y+14, 243), ZINC)
    # Cross-braced webs on twin beams. Keep the cable pulley supported
    # by the track while it travels between the road and the south cart.
    for x in (1217, 1345):
        for z in (245, 282):
            t((x-10, -1718, z), (x+10, -1177, z+6), NAVY)
        for i in range(9):
            y = -1718+i*60
            l, h = (250, 283) if i % 2 else (283, 250)
            m.girder("yz", (y, l), (y+60, h), x-3, x+3, 5, STEEL)
        t((x-5, -1703, 243), (x+5, -1672, 247), IRON)
        t((x-5, -1222, 243), (x+5, -1192, 247), IRON)
    t((1204, -1381, 236), (1358, -1329, 247), STEEL)
    t((1245, -1372, 224), (1317, -1338, 240), BAND)
    m.prop("props_canal/winch02", (1281, -1355, 247), 90, solid=0)
    m.prop(CITY+"pulleyhook01", (1281, -1355, 86), 35, solid=0)
    m.prop(CITY+"light_industrialbell01_on", (1395, -1682, 222), solid=0)
    m.lamp((1376, -1662, 190), NEUTRAL, 239, 486)
    # The maintenance end of the trolley. Its greased cable drum stains
    # the ground directly below the gearbox when parked here.
    m.entity("infodecal", (1284, -1648, 1), texture="decals/decalstain006a")
    m.entity("infodecal", (1420, -1332, 1), texture="decals/decalstain005a")
    m.entity("infodecal", (546, -1387, 1), texture="decals/decaltiremark001a")
    m.entity("infodecal", (1643, -1312, 1), texture="decals/decaltiremark001a")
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
    # The small calibration range is enlarged for the balance test.
    # Only the deck moves the pointer. Walking the curb or reaching
    # for a ticket from the desk leaves the empty reading exposed.
    t((-312, -1122, 48), (-196, -1100, 89), NAVY)
    t((-315, -1127, 89), (-193, -1097, 93), ZINC)
    enamel(m, "gw_beam", (-254, -1124, 69), "south", 108, 27)
    t((-312, -1126, 47), (-196, -1119, 55), STEEL)
    # 0 / 80 / 160 kg. A first touch adds one division. Resetting the
    # tare removes one permanently, including on return to this BSP.
    t((-306, -1131, 43), (-202, -1123, 47), STEEL)
    t((-309, -1134, 43), (-302, -1120, 53), IRON)
    t((-206, -1134, 43), (-199, -1120, 53), IRON)
    hand = [m.brush((-259, -1133, 46), (-249, -1127, 55), ZINC, 4),
            m.brush((-258, -1134, 48), (-250, -1133, 54), BAND, 4),
            m.brush((-255, -1130, 55), (-253, -1128, 67), IRON, 4)]
    m.entity("func_movelinear", (-254, -1129, 56), children=hand, targetname="gw_needle",
             movedir="0 0 0", startposition=.5, movedistance=80, speed=131, spawnflags=8,
             disableshadows=1, disableshadowdepth=1)
    m.entity("math_counter", (-258, -1081, 66), targetname="gw_balance",
             min=0, max=2, startvalue=1, events=[out("OutValue", "gw_ratio", "InValue")])
    m.entity("math_remap", (-258, -1081, 82), targetname="gw_ratio",
             in1=0, in2=2, out1=0, out2=1, events=[out("OutValue", "gw_needle", "SetPosition")])
    m.entity("trigger_multiple", (-284, -1363, 9), spawnflags=1, wait=.2,
             targetname="gw_deck", children=[m.brush((-605, -1468, 2), (38, -1257, 13), TRIGGER)],
             events=[out("OnStartTouchAll", "gw_balance", "Add", "1"),
                     out("OnEndTouchAll", "gw_balance", "Subtract", "1")])
    # The removable stop is on the near lip of the bed. Give it its
    # own vertical travel, separate from the horizontal counterweight.
    t((-254, -1148, 40), (-234, -1134, 44), IRON)
    for u in (-252, -238):
        t((u, -1149, 43), (u+3, -1139, 47), STEEL)
    catch = [m.brush((-247, -1145, 35), (-241, -1139, 49), STEEL, 4),
             m.brush((-250, -1151, 47), (-238, -1141, 51), BAND, 4),
             m.brush((-246, -1140, 47), (-242, -1129, 50), IRON, 4)]
    m.entity("func_movelinear", (-244, -1143, 45), targetname="sw_detent", children=catch,
             startposition=0, movedir="-90 0 0", movedistance=10, speed=43,
             spawnflags=8, disableshadows=1, disableshadowdepth=1)
    m.entity("logic_relay", (-233, -1081, 66), targetname="gw_zero",
             events=[out("OnTrigger", "sw_detent", "Open", "", 0, 1),
                     out("OnTrigger", "gw_balance", "Subtract", "1", .15, 1)])
    m.entity("func_button", (-254, -1136, 62), targetname="gw_tare", spawnflags=1025,
             wait=.65, sounds=0, children=[m.brush((-311, -1153, 43), (-197, -1132, 87), INVISIBLE)])
    # Narrow zinc rain hood carried on wall brackets. Keep both the
    # laundry arrow and the view down the weighing road clear.
    t((-384, -1177, 134), (-149, -1041, 142), ZINC)
    t((-158, -1178, 131), (-148, -1040, 142), IRON)
    for y in (-1155, -1056):
        t((-382, y-4, 124), (-148, y+4, 134), STEEL)
        m.girder("xz", (-376, 81), (-306, 128), y-4, y+4, 5, STEEL)
    m.prop(CITY+"light_domelight02_on", (-258, -1148, 134), solid=0)
    m.lamp((-258, -1159, 104), WARM, 82, 190)
    m.prop("props_silo/handtruck", (-338, -931, 0), -91, kind="dynamic_override")
    # It is the side of the office, not a free-floating waypoint.
    # The arrow faces the driver who has just turned north off the
    # scales. Read the name of the scales from the returning footpath.
    for u in (-342, -212):
        t((u-3, -1172, 141), (u+3, -1166, 188), STEEL)
    for v in (-1158, -1063):
        t((-157, v-3, 141), (-151, v+3, 182), STEEL)
    enamel(m, "gw_turn", (-277, -1176, 169), "south", 176, 39, thickness=5)
    enamel(m, "gw_scale", (-146, -1111, 166), "east", 124, 30, thickness=6)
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
    m.entity("infodecal", (1510, -1871, 92), texture="decals/decal_posters001a")
    for x, y, a in ((1010, -989, -5), (1658, -998, 7)):
        m.prop(CITY+"concrete_barrier001a", (x, y, 0), a+90, kind="dynamic_override")
    m.finish()


def load_ticket(m):
    t = m.trim
    # Blank blackboard on the crane upright with the one live docket.
    # Clamp and pencil ledge are above the concrete foot of the jib.
    for z in (37, 85):
        t((1120, -1214, z), (1141, -1203, z+5), IRON)
    t((1118, -1236, 33), (1123, -1182, 91), NAVY)
    t((1111, -1238, 30), (1123, -1180, 34), TIMBER)
    t((1116, -1233, 37), (1118, -1185, 85),
      sides(STEEL, west=fit("city27/rail/gw_docket", 512, 512)), 8)
    t((1114, -1215, 82), (1118, -1203, 88), ZINC)
    m.entity("func_button", (1110, -1209, 63), targetname="sw_board", spawnflags=1025,
             wait=.65, sounds=0, children=[m.brush((1102, -1236, 36), (1113, -1182, 91), INVISIBLE)])
    # A matching plate bolted across the centre of the tailgate.
    enamel(m, "gw_kerb", (1205, -1354, 52), "west", 52, 13, thickness=6)
    # The loader's control faces the tailgate from the south beam.
    t((1160, -1699, 31), (1189, -1664, 92), STEEL)
    t((1161, -1665, 36), (1188, -1661, 87), NAVY)
    t((1164, -1662, 49), (1166, -1659, 68), ZINC)
    for z in (72, 76, 80):
        t((1165, -1662, z), (1186, -1659, z+2), IRON)
    # The gate unit is on a lower plinth. The reader faces the incoming
    # driver, away from the narrow passage between the barrier and booth.
    enamel(m, "gw_gate", (1900, -1511, 32), "west", 39, 11, thickness=7)
    t((1898, -1525, 42), (1906, -1497, 72), "metal/metalcombine001")
    m.prop("props_combine/combinebutton", (1897, -1511, 57), 180, kind="dynamic_override", solid=0)
    m.entity("func_button", (1887, -1511, 55), targetname="sw_reader", spawnflags=1025,
             wait=.65, sounds=0, children=[m.brush((1877, -1535, 24), (1892, -1487, 79), INVISIBLE)])
    # One tub per lorry. Only the can in the gated lane is removed
    # when the carbon is stamped for the house.
    m.prop(WASTE+"laundry_cart002", (1766, -1732, 22), 0, kind="dynamic_override",
           name="sw_tub", solid=6)
    # The missing part of load 41 is still beside the barrier. A shovel
    # sits against the receiving wall above the spill from the last load.
    coal = Surface("nature/gravelfloor001a", .114, .114)
    # A full bottom and a sloped top between the long lips of the
    # steel cart. The ridge is set back from the edge by the shovel.
    rim = [(1745, -1746, 35), (1787, -1746, 35), (1787, -1718, 35), (1745, -1718, 35)]
    base = [(x, y, 31) for x, y, _ in rim]
    a, b, c, d = rim
    peak = (1761, -1736, 43)
    crown = (1774, -1727, 42)
    faces = [base, *[[base[i-1], base[i], rim[i], rim[i-1]] for i in range(4)],
             [a, b, peak], [a, peak, d], [d, peak, crown], [d, crown, c],
             [b, c, crown], [b, crown, peak]]
    heap = [m.polyhedron(faces, [coal]*len(faces), 8)]
    m.entity("func_brush", (1766, -1732, 37), targetname="sw_coke", children=heap, solidity=1,
             rendercolor="70 68 67", disableshadows=1, disableshadowdepth=1)
    m.prop(JUNK+"shovel01a", (1804, -1856, 33), angles=(-17, 90, 0), kind="physics",
           name="sw_shovel", spawnflags=1)
    m.entity("infodecal", (1766, -1702, 0), texture="decals/decalstain010a")
    m.finish()


def return_main(m):
    """Connect the right-hand manifold and permit one real valve turn."""
    t = m.trim
    x, y, h = 346, 958, 93
    # A horizontal takeoff from the tall riser. Orient the existing
    # valve body towards the return pipe and add only the missing rim.
    t((333, 958, 81), (359, 989, 106), IRON)
    t((337, 954, 85), (355, 958, 101), ZINC)
    axle = m.brush((343, 951, 90), (349, 960, 96), ZINC)
    m.entity("func_door_rotating", (x, y, h), targetname="sw_spindle",
             children=[axle], speed=115, wait=-1, distance=164, dmg=0,
             spawnflags=8+16+32+128+512)
    m.prop(PIPES+"valvewheel001", (x, y, h), angles=(90, -90, 0), kind="dynamic_override",
           parentname="sw_spindle", solid=0, name="sw_handle")
    m.entity("func_button", (x, y-24, h), targetname="sw_valve", spawnflags=1025, wait=.65,
             sounds=0, children=[m.brush((328, 926, 75), (364, 944, 112), INVISIBLE)])
    # The hasp reaches over one spoke. Leave the wheel, its boss
    # and the other spokes readable, even with a prompt on screen.
    strap = [m.brush((336, 944, 73), (340, 948, 96), STEEL, 4),
             m.brush((336, 944, 71), (340, 971, 76), IRON, 4),
             m.brush((336, 944, 94), (340, 964, 98), BAND, 4),
             m.brush((337, 940, 88), (339, 946, 91), ZINC, 4)]
    m.entity("func_brush", (338, 946, 87), targetname="sw_clasp", solidity=1, disableshadows=1,
             disableshadowdepth=1, children=strap)
    m.prop(WASTE+"prison_padlock001a", (338, 941.5, 86), -90, kind="dynamic_override",
           solid=0, name="sw_padlock", disableshadows=1, disableshadowdepth=1)
    for u in (311, 381):
        t((u-2, 989, 39), (u+2, 993, 151), STEEL)
        t((u-5, 986, 39), (u+5, 996, 49), IRON)
    enamel(m, "gw_heating", (346, 983, 141), "south", 101, 24, thickness=7)
    # The return from the wash house enters the clean end of the
    # works. Its supply elbow is on the other side of the walkway.
    pipe(m, "x", 330, 1082, 1004, 67, 6, ZINC, (385, 555, 748, 927, 1050))
    for u in (413, 573, 753, 933):
        t((u-6, 995, 39 if u == 413 else 0), (u+6, 1012, 62), STEEL)
    t((1070, 991, 58), (1087, 1014, 202), IRON)
    pipe(m, "y", 479, 1011, 1078, 194, 8, STEEL, (520, 707, 825, 971))
    for u in (1067, 1089):
        t((u-2, 763, 181), (u+2, 770, 226), STEEL)
    t((1065, 763, 181), (1091, 770, 187), STEEL)
    t((1068, 464, 182), (1089, 504, 205), IRON)
    # Small relief nipple. At the normal interaction distance the jet
    # must clear the spokes and stay below the illuminated enamel sign.
    pipe(m, "x", 359, 370, 964, 99, 3, ZINC)
    pipe(m, "x", 360, 364, 964, 99, 5, IRON)
    m.entity("env_steam", (370, 964, 99), targetname="sw_vent", angles="-12 -10 0",
             InitialState=0, Type=0, SpreadSpeed=6, Speed=72, StartSize=5,
             EndSize=14, JetLength=48, Rate=43, rendercolor="154 206 249",
             renderamt=219, RollSpeed=5)
    m.finish()


def load_actions(m):
    """Keep the view, collision, I/O and persistent quest flags together."""
    def relay(name, pos, *commands):
        m.entity("logic_relay", pos, targetname="sw_"+name, spawnflags=2,
                 events=[out("OnTrigger", *command) for command in commands])

    def sound(name, pos, path):
        m.entity("ambient_generic", pos, message=path, targetname="sw_"+name,
                 health=6, radius=469, pitch=100, pitchstart=100, spawnflags=16+32)

    sound("click", (-237, -1164, 69), "buttons/lever4.wav")
    sound("stamp", (1872, -1512, 75), "buttons/combine_button3.wav")
    sound("purge", (350, 944, 115), "ambient/gas/steam2.wav")
    relay("unlock", (398, 942, 64), ("sw_clasp", "Disable"), ("sw_padlock", "Disable"))
    relay("run_state", (398, 942, 80), ("sw_unlock", "Trigger"), ("sw_spindle", "Open"),
          ("sw_valve", "Kill"), ("sw_board", "Kill"), ("sw_reader", "Kill"))
    relay("run", (398, 942, 96), ("sw_run_state", "Trigger"), ("sw_purge", "PlaySound", "", .42),
          ("sw_vent", "TurnOn", "", .48), ("sw_vent", "TurnOff", "", 2.17))
    relay("clear_state", (-192, -1098, 67), ("gw_zero", "Trigger"),
          ("sw_clasp", "Enable"), ("sw_padlock", "Enable"))
    relay("press_state", (-192, -1098, 83), ("sw_run_state", "Trigger"), ("gw_zero", "Trigger"))
    relay("stamp_it_state", (1865, -1520, 32), ("sw_barrier", "Open"), ("sw_freight", "Open"),
          ("sw_tub", "Kill"), ("sw_coke", "Kill"), ("sw_clasp", "Enable"), ("sw_padlock", "Enable"))
    relay("stamp_it", (1865, -1520, 48), ("sw_stamp_it_state", "Trigger"), ("sw_stamp", "PlaySound"))
    relay("clear", (-192, -1098, 99), ("sw_clear_state", "Trigger"), ("sw_click", "PlaySound"))
    relay("press", (-192, -1098, 115), ("sw_press_state", "Trigger"), ("sw_click", "PlaySound"))
    relay("spent", (-173, -1098, 99), ("gw_tare", "Kill"), ("sw_valve", "Kill"),
          ("sw_board", "Kill"), ("sw_reader", "Kill"))


def factor_office(m):
    """The gatekeeper's cabin looks down on the newer Combine checkpoint.

    The stair is inside the brick pier. Only its high narrow light, the
    projecting office and the cable run to the reader are visible here.
    The lintels line up with the steel gallery crossing the old doors.
    """
    t = m.trim
    # Return the plinth around both flanks of the truck bay.
    t((2055, -1872, 0), (2064, -1536, 39), BASE)
    t((2051, -1872, 39), (2064, -1536, 44), GRANITE)
    t((1834, -1872, 0), (2055, -1862, 37), BASE)
    t((1834, -1872, 37), (2055, -1859, 43), GRANITE)
    t((2045, -1872, 0), (2064, -1849, 373), CLAY)
    t((2048, -1562, 0), (2064, -1536, 377), CLAY)
    t((2049, -1872, 367), (2065, -1570, 382), GRANITE)
    # The tall stair window and its return into the recess are visible
    # from the lorry. The transom falls between the two floors.
    mill_light(m, 2064, -1808, "west", 59, 188, 109, SOOT)
    mill_light(m, 1946, -1872, "north", 131, 105, 119, SOOT)
    t((1824, -1872, 231), (1844, -1858, 326), FIRE)
    t((1834, -1872, 258), (2064, -1854, 273), GRANITE)
    # Braced iron observation bay. The lower edge clears the original
    # booth, the small canopy protects an otherwise exposed field desk.
    t((2002, -1740, 195), (2064, -1559, 211), BASE)
    t((2009, -1731, 211), (2064, -1568, 340), SOOT)
    t((1998, -1741, 336), (2066, -1556, 346), NAVY)
    t((1995, -1745, 346), (2066, -1552, 350), ZINC)
    for y in (-1721, -1576):
        t((2000, y-4, 203), (2010, y+4, 337), IRON)
        m.girder("xz", (2057, 145), (2010, 195), y-5, y+5, 10, IRON)
    mill_light(m, 2009, -1649, "west", 124, 69, 247, IRON, glazed=True)
    mill_light(m, 2037, -1731, "south", 31, 69, 247, IRON, divided=False)
    m.prop(CITY+"light_industrialbell01_on", (2026, -1641, 195), solid=0)
    m.lamp((2000, -1640, 161), WARM, 157, 290)
    # The ceramic pot and the separate metal enclosure have a conduit
    # leading towards the booth and a trench across to the pedestal.
    t((2049, -1789, 83), (2063, -1733, 91), STEEL)
    t((2025, -1786, 80), (2054, -1736, 89), IRON)
    m.girder("xz", (2062, 48), (2028, 81), -1748, -1742, 5, STEEL)
    m.prop(CITY+"substation_transformer01d", (2042, -1759, 118), 180, solid=0)
    t((2037, -1754, 145), (2041, -1750, 196), IRON)
    t((1984, -1566, 0), (2054, -1556, 1.3), STEEL)
    t((1924, -1566, 0), (1984, -1556, 1.3), STEEL)
    t((1924, -1556, 0), (1934, -1530, 1.3), STEEL)
    # Drain below the pitched roof. Two cast collars and a bent shoe
    # carry the water past the plinth to an iron slot in the paving.
    t((1703, -1861, 27), (1713, -1851, 315), ZINC)
    for z in (64, 171, 275):
        t((1700, -1872, z), (1716, -1849, z+5), IRON)
    t((1701, -1872, 300), (1715, -1849, 315), IRON)
    m.girder("yz", (-1856, 31), (-1836, 9), 1702, 1714, 11, ZINC)
    t((1684, -1851, 0), (1731, -1816, 1), IRON)
    for x in range(1689, 1730, 7):
        t((x, -1849, 1), (x+2, -1819, 2), STEEL)
    m.finish()
    # Each mark belongs to a source of water, oil or abrasion. Avoid
    # projecting across the moving platform, doors and the lamp clips.
    for at, name in (((1634, -1872, 102), "decalstain012a"),
                     ((1711, -1796, 0), "decalstain009a"),
                     ((1948, -1872, 77), "decalstain011a"),
                     ((2064, -1786, 62), "decalstain007a"),
                     ((1994, -1775, 0), "decalstain003a"),
                     ((1138, -1453, 0), "decaltiremark001a"),
                     ((1337, -1406, 0), "decalstain006a"),
                     ((901, -1699, 0), "decalstain007a"),
                     ((374, -1178, 0), "decalstain010a")):
        m.entity("infodecal", at, texture="decals/"+name)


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
                               (1546, -1668, 0, 1546, -1570),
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
    m.entity("env_fog_controller", (90, -244, 146), fogenable=1, fogstart=1488, fogend=11008,
             fogmaxdensity=.81, fogcolor="148 163 171", fogcolor2="197 189 163",
             use_angles=1, angles="0 142 0", farz=15104, spawnflags=1)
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
    for x in (-812, -600, -393, -175, 102, 349, 633, 925, 1114, 1553, 1778, 2052, 2186):
        m.node(x, -1354, 8)
    # Avoid the lorry, its tail and the arm at the vehicle gate. The
    # two strips meet on the south side, through the space by the booth.
    for x in (1102, 1302, 1544, 1816):
        m.node(x, -1478, 7)
    for x in (1046, 1283, 1532):
        m.node(x, -1240, 7)
    m.node(1833, -1584, 5)
    m.node(1967, -1565, 5)
    for x in (-266, 16, 277, 531, 789, 1027, 1279, 1513, 1749):
        m.node(x, -1633, 6)
    for x in (-72, 148, 392, 617, 888, 1158, 1390, 1628, 1888):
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
    quench_bay(m)
    check_gate(m)
    laundry(m)
    tanks(m)
    steam(m)
    stores(m)
    freight_control(m)
    coal_bridge(m)
    receiving(m)
    load_ticket(m)
    return_main(m)
    load_actions(m)
    factor_office(m)
    electric(m)
    services(m)
    freight_fields(m, S, N)
    return m
