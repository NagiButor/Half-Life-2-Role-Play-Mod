"""From the gasworks to the railway. All distances here are Hammer units.

The old plant backs onto settling fields. The truck lane takes the dry
ridge through the middle. Above the outfall a narrow shelf follows the
poplars, while the power company's wayleave runs below the road towards
the allotments. Both paths meet the haul road before the sorting tracks.
"""
from __future__ import annotations

from math import cos, exp, hypot, radians, sin

from allotment import allotment
from architecture import CLIP, ND, SKY, Surface, fit, fitted_panel, sides
from foundry import path as casting
from pump import main as pipe
from railway import BASE, BRICK, CONC, GRANITE, IRON, STEEL, ZINC
from rail_cut import abutment, rail_cut, survey
from terrain import Ground, clamp, curve, ramp
from wayside import CUTTING, SLAG, plant, split_rail, stock


GATE = 2496
SOUTH, NORTH = -5184, 9216
MOUTH, MILL_END, MOUTH_Z = survey("industrial")
TRACK = ((2496, -1350, 0), (3264, -1350, 0), (4720, -812, .72),
         (6070, 840, 1.36), (7500, 2965, 1.15), (9050, 4200, .24),
         (9855, MILL_END, 0), (MOUTH, MILL_END, 0))
LEVELS = ((GATE, 0, 0), (3184, 3, .01), (4636, 76, 0), (6610, 28, .02),
          (8596, 146, 0), (9860, MOUTH_Z, 0), (MOUTH, MOUTH_Z, 0))
LOW = ((2910, -1350, 0), (4300, -2288, -.33), (5770, -2380, .31),
       (7020, -1570, .94), (8470, 70, 1.1), (9068, 1680, 2.55),
       (9410, 3240, 4.2), (9636, 3929, 1.0), (10108, 4315, .2))
HIGH = ((3030, -1350, 1.9), (3712, 1060, 2.4), (4016, 2520, 4.2),
        (4824, 4852, 1.0), (6464, 5670, -.04), (7890, 5300, -.33),
        (9480, 4540, -.62), (9960, 4315, 0))
# Footpaths follow the rim, then cut through it to reach the rail bed.
LOW_GRADE = ((2910, 0, 0), (3336, 3, .04), (4100, 108, .042),
             (4660, 93, -.052), (5480, 82, .01), (6110, 49, -.10),
             (6940, -84, -.041), (7200, -94, .024), (7710, -33, 0),
             (8350, -33, 0), (8650, 18, .105), (9220, 80, .087),
             (9510, 114, 0), (9675, 114, 0), (9940, 91, .015), (10108, 96, 0))
HIGH_GRADE = ((3030, 2, .01), (3290, 66, .246), (3550, 106, 0),
              (3880, 106, 0), (4100, 164, .023), (4275, 137, -.29),
              (4483, 78, -.174), (4800, 46, -.122), (5110, -3, -.08),
              (5700, -57, -.053), (6300, -34, .052), (6810, -19, .067),
              (7477, 42, 0), (8380, 9, .009), (9190, 92, .046), (9960, 96, 0))
# Surveyed pads. Tops of all four plinths of a tower must be level.
GRID = ((3664, -2832, 68), (5736, -760, 10), (7808, 1312, 18), (9880, 3384, 114))
PLOT = (8160, -562, -33)
PUMP = (4792, 2972, 52)
SIDING = (3376, 1290, 106)
LAYBY = (5992, -217, 10)


def along(x, y, course):
    """Signed crossfall distance on the road or one of its footpaths."""
    slope = (curve(x+2, course) - curve(x-2, course)) / 4
    return (y - curve(x, course)) / hypot(1, slope)


def apron(x, y, place, hw, hh, blend):
    a, b, _ = place
    return ramp(blend, 0, hypot(max(0, abs(x-a)-hw), max(0, abs(y-b)-hh)))


def crown(x):
    return curve(x, LEVELS)


def ground(x, y):
    # Large features first. The dry embankment and the little drain on
    # each shoulder are shaped over that survey, never cut into the road.
    d = abs(along(x, y, TRACK))
    def rise(cx, cy, width, reach):
        return exp(-(((x-cx)/width)**2 + ((y-cy)/reach)**2))
    z = (54 + 246*rise(3390, 3690, 1250, 2970) + 136*rise(7690, 7010, 2550, 1480)
         - 311*rise(6050, 3620, 1580, 1640) - 140*rise(7560, -944, 1786, 1880)
         + 101*rise(5620, -3310, 1580, 607) + 57*sin(x/1266+y/953)
         + 23*sin(x/458-y/376) + 12*cos(x/193+y/237))
    z += ramp(-2750, SOUTH+256, y) * (658 + 114*sin(x/693) + 125*cos(x/389))
    z += ramp(6150, NORTH-64, y) * (642 + 148*sin(x/834) + 175*cos(x/355))
    z += ramp(4272, GATE+45, x)*ramp(1730, 3630, abs(y)) * (582 + 98*sin(y/346))
    z += ramp(9178, MOUTH-68, x) * ramp(970, 1655, abs(y-MILL_END)) * (498 + 72*sin(y/316))
    z += 5.7*sin(x/111+y/75) + 3.7*sin(x/58-y/91)
    for pad, width, depth in ((PLOT, 493, 331), (PUMP, 271, 298), (SIDING, 292, 475)):
        z += apron(x, y, pad, width, depth, 404) * (pad[2] - z)
    camber = (min(d, 211)*.052 + 17*exp(-((d-249)/59)**2))
    ditch = ramp(2930, 3470, x) * ramp(10300, 9550, x)
    z += ramp(710, 170, d) * (crown(x)-ditch*camber-z)
    z -= 3.6*ditch*exp(-((d-68)/34)**2)
    for trail, profile in ((LOW, LOW_GRADE), (HIGH, HIGH_GRADE)):
        left, right = trail[0][0], trail[-1][0]
        if not left < x < right:
            continue
        width = abs(along(x, y, trail))
        shoulder = ramp(362, 50, width)*ramp(left, left+126, x)*ramp(right, right-102, x)
        z += shoulder * ramp(96, 376, d) * (curve(x, profile) - z)
    # The strainer door has a separate cart ramp down the east face.
    if 3990 < x < 4580 and abs(y-PUMP[1]) < 246:
        tread = 164 + (PUMP[2]-164)*clamp((x-4120)/380)
        z += ramp(3990, 4120, x)*ramp(4580, 4510, x)*ramp(246, 86, abs(y-PUMP[1]))*(tread-z)
    for pad in GRID:
        w = clamp((hypot(x-pad[0], y-pad[1]) - 364) / 265)
        z += (1-w*w*(3-2*w)) * (pad[2] - z)
    # Machinery stays level even when the driveway falls away on its
    # outside edge. Feather the pad out before the lane centreline.
    grade = apron(x, y, LAYBY, 272, 165, 178) * ramp(126, 225, d)
    z += grade * (LAYBY[2]-z)
    # Use the real slab at both ends. The edge vertices on either side
    # meet precisely at the back of the gate sill / brick abutment.
    yard = ramp(2980, GATE+66, x)*ramp(3080, 2450, abs(y))
    end = ramp(MOUTH-586, MOUTH-110, x)*ramp(920, 291, abs(y-MILL_END))
    z *= 1-yard
    z += end * (MOUTH_Z-z)
    return x, y, z


def paint(x, y):
    # Two coke-black wheel paths plus the paler strip between the ruts.
    d = abs(along(x, y, TRACK))
    ridge = .87 - .68*ramp(69, 0, d) + .21*ramp(63, 21, abs(d-73))
    margin = d+18*sin(y/81)+14*cos(x/142)
    a = ramp(189, 114, margin) * ridge
    for marks, width in ((LOW, 98), (HIGH, 92)):
        if marks[0][0] < x < marks[-1][0]:
            a = max(a, ramp(width*1.32, width*.36, abs(along(x, y, marks)))*.69)
    for spot, w, h in ((PLOT, 386, 199), (SIDING, 304, 318), (PUMP, 206, 231)):
        a = max(a, .87*apron(x, y, spot, w, h, 186))
    a = max(a, .72*apron(x, y, (4358, PUMP[1], 0), 222, 37, 109))
    # Fan of churned aggregate between the road and the line truck.
    fan = apron(x, y, LAYBY, 259, 146, 169)
    if 5140 < x < 5918:
        local = curve(x, ((5140,-409,.93), (5524,-147,.24), (5918,-214,-.18)))
        fan = max(fan, ramp(207, 68, abs(local-y)))
    a = max(a, .84*fan)
    for spot in GRID:
        a = max(a, .72*apron(x, y, spot, 155, 155, 200))
    a = max(a, ramp(-55, -148, ground(x, y)[2]))
    return clamp(a + .068*sin(x/57 + y/94) + .065*cos(x/101-y/170))


def make_ground(m):
    # 64 HU samples near the wheel tracks. The distant grass patches
    # omit the detail sprites. Keep the same base image and phase.
    xs = [2496, 3008, 3520, 4032, 4544, 5056, 5568, 6080, 6592,
          7104, 7616, 8128, 8640, 9152, 9664, 10176, MOUTH]
    ys = [-5184, -4160, -3392, -2880, -2368, -1856, -1344, -832, -320,
          192, 704, 1216, 1728, 2240, 2752, 3264, 3776, 4288, 4800,
          5312, 5824, 6336, 6976, 7936, 8576, 9216]
    # Continuous forest grass underneath both earth and crushed slag.
    # At a boundary between the two textures share a row of grass vertices.
    band = {}
    for u, v in zip(ys, ys[1:]):
        for l, r in zip(xs, xs[1:]):
            x, y = (l+r)/2, (u+v)/2
            d = abs(along(x, y, TRACK))
            apron_d = apron(x, y, SIDING, 395, 570, 305)
            bare = y >= 6850 or y <= -3550 or x < 2900 or apron_d > 0
            bare |= any(apron(x, y, spot, 475, 385, 350) > 0 for spot in (PLOT, PUMP, *GRID))
            bare |= any(m[0][0]-128 < x < m[-1][0]+256 and abs(along(x, y, m)) < 462
                        for m in (LOW, HIGH))
            if d <= 705 or (5150 < x < 6650 and -810 < y < 455):
                material = SLAG
            elif (y > 5830 or y < -3072 or x > 9330 and y < 1740
                  or x < 3960 and y > 2460):
                material = CUTTING
            else:
                material = "nature/blendgrassdirt01" + ("_noprop" if bare else "")
            band[l, u] = (material, 32 if d < 1320 else 48)
    def material_at(a, b):
        return band[a, b][0].removesuffix("_noprop")

    shared = set()
    for j, y in enumerate(ys[:-1]):
        for i, x in enumerate(xs[:-1]):
            mat = material_at(x, y)
            if i and material_at(xs[i-1], y) != mat:
                shared.update((x, y+(ys[j+1]-y)*k/8) for k in range(9))
            if j and material_at(x, ys[j-1]) != mat:
                shared.update((x+(xs[i+1]-x)*k/8, y) for k in range(9))

    def mix(x, y):
        return 0 if (x, y) in shared else paint(x, y)

    def shale(x, y):
        # Exposed faces show through turf at the crown of the railway
        # cut. Preserve the same grass UVs on both sides of each join.
        if (x, y) in shared:
            return 0
        dx = ground(x+51, y)[2]-ground(x-51, y)[2]
        dy = ground(x, y+51)[2]-ground(x, y-51)[2]
        strata = .17*sin(x/194+y/117) + .14*cos(y/74-x/109)
        return clamp(ramp(19, 64, hypot(dx, dy))*.9 + strata)

    def finish(l, r, a, b):
        mat, lm = band[l, a]
        return Surface(mat, .315, .315), shale if mat == CUTTING else mix, lm
    return Ground(m, xs, ys, ground, finish)


TOP = 2528
WASTE = "props_wasteland/"
WOODS = "props_foliage/"
CITY = "props_c17/"


def hull(m, a, b):
    """Structural plug under the terrain and sealed ends of the railway.

    a..b is the old yard opening. The gate sill, roof and side walls meet
    the existing works exactly there. None of the displacements seal.
    """
    sky = m.structural
    end0, end1 = abutment(m, "industrial", TOP)
    sky((GATE, SOUTH, -592), (MOUTH, NORTH, -560), ND, 64)
    sky((GATE, SOUTH, TOP), (MOUTH, NORTH, TOP+24), SKY, 64)
    for p, q in ((SOUTH-24, SOUTH), (NORTH, NORTH+24)):
        sky((GATE-24, p, -592), (MOUTH+24, q, TOP+24), SKY, 64)
    for p, q in ((SOUTH, a), (b, NORTH)):
        sky((GATE-24, p, -560), (GATE, q, TOP), SKY, 64)
    sky((GATE-24, a, -560), (GATE, b, -128), ND, 64)
    sky((GATE-24, a, 1520), (GATE, b, TOP), SKY, 64)
    for p, q in ((SOUTH, end0), (end1, NORTH)):
        sky((MOUTH, p, -560), (MOUTH+24, q, TOP), SKY, 64)
    # Earth behind the foot of the steep slopes helps hide the rest of
    # the exterior from a low viewpoint and keeps entities out of the void.
    for l, r, u, v, h in (
            (GATE, MOUTH, SOUTH, -4112, 115),
            (GATE, MOUTH, 7808, NORTH, 112),
            (GATE, 3112, 3628, 7808, 216),
            (10272, MOUTH, -4112, 2768, 120),
            (10272, MOUTH, 6368, 7808, 164)):
        sky((l, u, -560), (r, v, h), ND, 64)
    # Clip only over the skyline and seal the inaccessible strip behind
    # the power fence. No clip on the footpath or under the arch.
    for x, xx, y, yy in ((GATE, MOUTH, -4390, -4350), (GATE, MOUTH, 8136, 8176),
                         (GATE+299, GATE+330, b, 8136), (GATE+146, GATE+188, -4350, a),
                         (MOUTH-163, MOUTH-124, -4350, end0),
                         (MOUTH-163, MOUTH-124, end1, 8136)):
        m.trim((x, y, -430), (xx, yy, TOP), CLIP, 64)
    m.finish()


def wires(m):
    """The six cables are parallel to the maintenance easement.

    Each leg of the stock pylon is on its own concrete footing. The
    pivot is 761 HU above the soles. Crossarms are local Y, 191 HU off
    the tower axis. Keep the shadows of the lattice on the ground.
    """
    for x, y, z in GRID:
        m.prop(WASTE+"powertower01", (x, y, z+784), 45)
        for dx, dy in ((0, 289), (289, 0), (0, -289), (-289, 0)):
            a, b = x+dx, y+dy
            m.trim((a-26, b-26, z-15), (a+26, b+26, z+18), BASE)
            m.trim((a-22, b-22, z+18), (a+22, b+22, z+24), CONC)
    m.finish()
    for j, height in enumerate((146, 335, 507)):
        for i, s in enumerate((-1, 1)):
            prefix = f"sw_grid{j}{i}_"
            for k, (x, y, z) in enumerate(GRID):
                end = k == len(GRID)-1
                m.entity("keyframe_rope" if end else "move_rope",
                         (x-s*135, y+s*135, z+784+height), targetname=prefix+str(k),
                         NextKey="" if end else prefix+str(k+1), Slack=74, Type=0, Subdiv=3,
                         RopeMaterial="cable/cable", Width=2.2, TextureScale=1, Collide=0)


def path(course, gap):
    """Equal horizontal steps, even on the steep turns."""
    if gap <= 0:
        raise ValueError("Spacing must be positive")
    prev = course[0][0], course[0][1]
    yield prev
    left = gap
    for x in range(course[0][0]+8, course[-1][0], 8):
        y = curve(x, course)
        d = hypot(x-prev[0], y-prev[1])
        while d >= left:
            f = left/d
            yield (round(prev[0]+(x-prev[0])*f), round(prev[1]+(y-prev[1])*f))
            left += gap
        left -= d
        prev = x, y


def travel(m, land):
    m.node(2378, -1350, 5)
    marked = []
    for course in (TRACK, HIGH, LOW):
        for x, y in path(course, 174):
            if any(hypot(x-a, y-b) < 116 for a, b in marked):
                continue
            marked.append((x, y))
            m.node(*land.point(x, y, 6))
    for x, y in ((2777, -1325), (4439, -990), (6332, 1190), (7780, 3211),
                 (9968, 4302), (4464, 3206), (8018, -428)):
        m.entity("env_cubemap", land.point(x, y, 82), cubemapsize=0)
    for x, y, radius, sound in ((4056, -1422, 1916, "light_forest"),
                                (7518, -460, 2380, "light_forest"),
                                (4777, 1857, 1840, "light_forest"),
                                (5928, 4946, 2090, "frogpond"),
                                (8799, 5414, 2190, "light_forest"),
                                (9797, 2809, 2350, "light_forest")):
        m.entity("env_soundscape", land.point(x, y, 82), radius=radius, soundscape="ep2_forest."+sound)


def wheel_track(m, land):
    """Two tyre runs compacted into the slag from gate to underbridge.

    The mounted EP2 track is a single truck width. Its ragged edges
    expose the wider swept shoulders. Survey more closely at the bends
    so the tracks miss the pond, rail and gate posts for the entire run.
    """
    rows = []
    for x in (2496, 2960, 3280, 3592, 3912, 4270, 4580, 4818, 5050, 5280,
              5620, 5952, 6304, 6640, 7008, 7392, 7680, 7912, 8176, 8464,
              8752, 9050, 9429, 9855, 10160, 10523):
        slope = (curve(x+5, TRACK) - curve(x-5, TRACK)) / 10
        width = (154 + 5*sin(x/460)) / hypot(1, slope)
        rows.append((x, curve(x, TRACK), slope*width, -width))
    land.wear(m, rows, "overlays/road_dirt_01b", advance=311)


def freight_fields(m, south, north):
    rail_cut(m, "industrial")
    hull(m, south, north)
    land = make_ground(m)
    wheel_track(m, land)
    wires(m)
    wayleave(m, land)
    settling(m, land)
    plant_water(m, land)
    allotment(m, land)
    escarpment(m, land)
    hedgerows(m, land)
    rising_ground(m, land)
    travel(m, land)


POOL = -126


def wayleave(m, land):
    """The second mast is where the grid crew left its repair vehicle.

    Approach along the old tyre fan, walk behind the truck and turn
    down beneath the bare conductors. The crew had cleared the first
    span. Tree cover resumes below the foundations on either side.
    """
    x, y, h = LAYBY
    # The stock truck has tyres at the front and bare rims at the back.
    # Jack up the rear about ten units, resting the two rims on cribbing.
    # Both supports stay fixed. The loose spare and spanner can be moved.
    m.prop("props_vehicles/truck001a", (x-53, y+37, h+64.12), angles=(4.2, 164, 0))
    for u, v, lift in ((16, 54, 4.42), (-5, -17, 4.9)):
        m.prop("props_junk/cinderblock01a", (x+u, y+v, h+lift),
               angles=(0, 164, 90), kind="dynamic_override", solid=6, DisableBoneFollowers=1)
    m.prop("props_vehicles/generatortrailer01", (x+167, y-27, h), 152)
    m.prop("props_junk/wood_spool01", (x+61, y-111, h+13.1), 12, kind="physics", spawnflags=1)
    m.prop(CITY+"tools_wrench01a", (x+38, y-107, h+26.33), 23, kind="physics", spawnflags=1)
    m.prop("props_vehicles/tire001b_truck", (x-39, y-108, h+6.75),
           angles=(90, 14, 0), kind="physics", spawnflags=1)
    m.entity("infodecal", (x-109, y-43, h+1), texture="decals/decalstain007a")
    # One side is open to the loader, the other backed by a rock shelf.
    stock(m, land, WOODS+"forestrock_cluster02", 6394, -125, 56, 22, 18, distance=3350)
    stock(m, land, WOODS+"forestrock_cluster01", 6548, -69, 23, 18, 14, distance=3180)
    for a,b,yaw in ((6226,109,48), (6243,181,4), (6579,-342,138)):
        stock(m, land, WOODS+"tree_stump01", a, b, yaw, 7, 14, distance=2570)
    plant(m, land, "hazel", (6142,76,116), (6313,-79,114), (6281,-24,247),
          (6304,-383,14), (5424,-453,62), (5480,-385,173), (6192,-546,22))
    plant(m, land, "rose", (6040,47,73), (6205,-8,74), (6335,-328,44), (6178,-388,24))
    plant(m, land, "sedge", (6196,-349,12), (6251,-311,42), (5819,-391,37),
          (5795,-395,101), (5684,-326,11), (5767,5,22), (6079,58,53))
    m.node(*land.point(5668, -45, 5))
    m.node(*land.point(5776, -241, 5))
    m.node(*land.point(5855, -389, 5))
    m.node(*land.point(6085, -397, 5))


def settling(m, land):
    """The failed outfall from the pump house drains into a single pool."""
    m.structural((4904, 2112, -560), (8216, 5552, POOL),
                 sides(top="nature/water_riverbed02"), 32)
    m.entity("water_lod_control", (4888, 3002, 116), cheapwaterstartdistance=320,
             cheapwaterenddistance=928)
    m.entity("ambient_generic", (5548, 3149, POOL+36), health=4, radius=706,
             pitch=91, pitchstart=91, message="ambient/levels/canals/water_rivulet_loop2.wav",
             spawnflags=0)


def hedgerows(m, land):
    """Successive views: the swept factory apron, a broken avenue, the
    marsh below the bend, the last poplar and the face of the railway.
    Keep the power easement, the sightline to the water tower and the
    walking line along the rim clear. The nursery rows end at the ditch.
    """
    def stand(kind, *sites):
        plant(m, land, kind, *sites)

    # The former truck queue was in shade. Two of the trees were cut
    # down for the power crossing. The inner ones frame the water tower.
    stand("pop", (3473,-973,32), (3771,-886,170), (4095,-802,219),
          (4633,-380,23), (4994,-79,132), (5595,591,287),
          (5951,1074,41), (6420,1802,2))
    stand("lime", (2972,-1840,120), (4219,-1490,210), (5244,128,58),
          (5782,1142,47), (6457,2017,270))
    stand("pear", (3090,-1924,94), (3576,-800,39), (4333,-1444,166),
          (4071,-686,84), (4519,-474,119), (4837,-121,181),
          (5615,838,200), (6480,1890,220))
    stand("dry", (4491,-1310,333))
    stand("hazel", (3021,-1770,204), (2901,-1794,78), (3580,-989,41),
          (4171,-851,192), (4242,-1470,68), (4645,-468,37), (4763,-387,176),
          (5634,627,134), (6494,1806,277), (6544,1915,199))
    stand("rose", (3458,-1034,9), (3540,-1008,4), (4305,-1471,170),
          (4563,-497,268), (4744,-445,77), (5487,492,20), (6415,1694,158))
    stand("tuft", (3105,-1095,66), (3142,-1112,136), (3420,-1051,193),
          (3966,-1474,309), (4012,-1452,197), (4630,-1168,241),
          (4724,-459,34), (6191,1687,45), (8083,3350,182), (8433,4118,40))
    # Self-seeded wood around the cut. The gaps at both banks of the pool
    # line up with the old discharge main, not with the survey grid.
    stand("lime", (2833,651,156), (2964,984,4), (2923,1925,48),
          (3250,2298,138), (3614,2526,271), (3779,3139,200), (3993,3575,50),
          (4454,1803,343), (4671,1735,162), (4748,1997,14),
          (5170,2191,292), (6486,2418,103), (7253,3251,76),
          (7241,4916,67), (7802,4946,124), (8230,4744,245))
    stand("old", (4011,949,56), (4535,1340,261), (4548,3887,334),
          (5199,4331,39), (7016,5076,321), (6312,2196,217),
          (8630,4582,325), (8743,5209,151))
    stand("snag", (5140,3681,33), (6592,2645,5), (5801,5241,330),
          (7643,4701,196), (8024,4416,232))
    stand("pear", (3594,2092,272), (3924,3158,146), (4724,1287,92),
          (4900,4000,8), (5133,4748,53), (6473,2177,54), (7456,3535,7),
          (6932,4958,191), (7551,4904,251), (8002,4791,96), (8853,4663,118))
    stand("hazel", (3358,2021,249), (4113,982,83), (3849,3156,20),
          (4543,3964,136), (5078,4163,215), (4878,1891,84), (5264,2373,222),
          (7212,3282,39), (7131,4891,74), (7244,5076,249), (8656,4642,104))
    stand("reed", (5375,3675,46), (5401,3729,72), (5408,3781,124),
          (5298,3842,1), (5438,3678,69), (5418,3594,78), (5591,2644,166),
          (5623,2586,87), (5692,2640,22), (6942,3301,160), (7071,3415,101),
          (6994,3392,274), (6941,3337,76), (7039,3428,29), (7079,3503,64),
          (7412,3884,91), (7569,4620,270), (7392,4625,128),
          (6025,4897,67), (6077,4931,109), (6142,4947,44), (6299,4991,89))
    # Stock from the nursery survives in the gardens on the warm side.
    stand("pear", (5806,-2098,34), (6462,-1501,97), (6538,-1585,112),
          (6882,-1931,244), (7388,-1514,114), (7637,-497,241),
          (7859,-22,131), (9034,218,45), (9338,571,216), (8812,1341,168),
          (8786,1493,213), (8843,1859,73), (9298,3764,141))
    stand("lime", (6439,-1144,128), (6648,-1552,172), (7630,-230,68),
          (7256,-399,98), (6848,-497,21), (8901,-585,15), (9142,306,20),
          (8787,1564,355), (9188,2773,202), (8536,3254,72))
    stand("pop", (5415,-1940,275), (5661,-1901,31), (5937,-1835,57),
          (7257,-2113,148), (8453,-1394,310), (8711,-1326,65),
          (9537,1691,158), (9756,1930,285))
    stand("dry", (7191,-27,111), (8576,1560,278), (9430,2452,190))
    stand("hazel", (6516,-1383,5), (7106,-272,201), (7641,-316,23),
          (8902,-711,250), (8790,1431,37), (9131,2803,71), (8634,3370,178))
    # Thorny scrub gathers at the signalling wall, away from the two
    # sight lines into the arch. It never hides the opening.
    stand("pop", (8660,5411,114), (9333,4990,206), (9602,4857,353))
    stand("old", (9992,4691,190), (9776,5188,5))
    stand("hazel", (10317,4707,309), (10228,4751,164), (10388,3988,188),
          (10172,3920,42), (10004,4717,76), (10089,4672,284))
    stand("rose", (10298,4649,88), (10443,4073,92), (10418,4642,23),
          (9960,4678,36), (9653,4853,36), (9264,3866,44))


def rising_ground(m, land):
    """Pine is taking over the higher, sandier ground.

    The long southern edge slopes towards the gardens, then breaks to let
    the transmission line out. To the north a strip of open meadow separates
    a small pioneer wood from the forest proper. Limit long-range cards to
    the reverse slopes, never mix them with the playable trees.
    """
    def stand(kind, *sites):
        plant(m, land, kind, *sites)

    # Below the easement.
    stand("lime", (2710,-2272,114), (2953,-2414,74), (3188,-2575,128),
          (4541,-2770,47), (5336,-2960,118), (5721,-2867,37),
          (6176,-2624,105), (7048,-2441,312), (7577,-2252,26))
    stand("old", (2791,-2772,14), (4918,-2779,251), (6462,-2972,33),
          (7900,-2585,58), (8672,-2297,125), (9550,-905,241))
    stand("pear", (3074,-2559,83), (4454,-2613,91), (6002,-2775,177),
          (6497,-2765,33), (6974,-2607,68), (8354,-1906,221), (9452,-642,197))
    stand("dry", (3310,-3579,260), (4775,-3236,130), (7303,-3034,331),
          (8028,-2210,84), (9582,-1126,124))
    # Scarps and outcrops alternate with the tall skyline. Belts are
    # irregular on the way round the basin but straight on the old plots.
    stand("tower", (2971,-3932,163), (4275,-3798,172), (6630,-3734,186),
          (8832,-3294,78), (9723,-2129,320), (9955,561,14),
          (4010,4660,93), (4420,6081,67), (7070,7430,114), (8913,6695,23),
          (9533,5836,261))
    stand("fir", (3334,-4091,46), (3895,-3840,331), (4701,-3623,284),
          (5062,-3867,151), (6031,-3617,234), (7202,-3689,282),
          (8019,-3537,135), (9538,-3224,177), (9751,-2718,76),
          (9276,-2008,301), (9700,-1338,29), (9377,-219,51),
          (9903,201,229), (9907,840,110), (10159,1169,268),
          (3438,3078,30), (3699,4038,215), (4418,5173,28), (5077,6068,283),
          (5521,5942,193), (6457,6659,317), (7017,6904,86),
          (7346,7494,234), (8042,6934,162), (8991,7213,70),
          (9371,6734,249), (9591,6127,167), (9807,5708,99), (10196,5491,147))
    stand("spruce", (2796,-3540,95), (4037,-3304,23), (4491,-3312,339),
          (5264,-3427,178), (5612,-3669,76), (5953,-3212,149), (6695,-3449,240),
          (7606,-3823,150), (7826,-3398,349), (8281,-2718,197), (9077,-2614,105),
          (9295,-1527,178), (9684,-704,55), (9656,188,78), (9744,1074,41),
          (3086,3006,82), (3422,3642,234), (3848,4447,138), (4042,4972,298),
          (4771,5518,86), (5202,5806,264), (5929,6348,160), (6408,7124,48),
          (7380,6345,223), (7793,6820,76), (8535,6480,207), (8921,5831,245),
          (9497,5628,131), (9827,6278,169), (10104,5183,270))
    stand("cedar", (2998,-3532,33), (3854,-3506,161), (4926,-3537,173),
          (6485,-3256,51), (7272,-3395,181), (8484,-3028,77), (8793,-2737,144),
          (9123,-1743,189), (9447,-415,217), (9823,1381,88),
          (3359,3260,48), (3879,3844,72), (3822,4671,339), (5163,6414,117),
          (5589,6231,60), (6632,6555,344), (7419,6618,11), (7698,6066,322),
          (8369,6212,46), (9068,6418,177), (9305,5946,116), (9555,5332,242))
    stand("sapling", (3621,-3474,62), (5137,-3306,301), (5421,-3109,145),
          (5953,-2887,86), (6672,-2498,124), (7487,-2647,19), (8801,-2059,5),
          (9120,-1137,47), (9390,736,312), (9134,792,126), (9633,1393,146),
          (3567,2673,245), (3717,3572,74), (4028,4337,116), (4481,5215,58),
          (5067,5641,26), (5806,6229,327), (6730,6293,121), (7860,5785,219),
          (8544,6043,87), (9177,5775,304), (9923,5484,102))
    stand("lime", (5924,6056,137), (6505,5993,225), (7089,6228,117),
          (7437,6015,334), (7792,5610,93), (9143,5195,243))
    stand("snag", (6923,6350,233), (8714,6147,317), (8612,-3129,120))
    # Fingers of woodland descend into the cut. Leave the clearing on
    # the line of the masts, and a long view through to the gardens.
    stand("cedar", (6216,-1519,39), (5998,-1630,171), (4797,-2014,23),
          (7550,2077,78), (7570,2447,161), (8374,2864,7), (8442,3053,128),
          (9558,417,303), (9970,-584,20), (9617,-1032,327))
    stand("fir", (4622,-1821,248), (4782,-1803,16), (6114,-1562,279),
          (6985,136,7), (8392,2430,243), (8331,2676,308),
          (9489,1796,17), (9742,1624,72), (10185,48,114), (9386,-730,153),
          (7568,7069,162), (8309,7409,152), (8604,7034,328), (6752,-4037,274))
    stand("spruce", (4522,-1711,116), (4907,-1893,307), (6968,264,136),
          (8037,2632,299), (8239,2805,199), (9502,1376,66), (9328,1125,104),
          (9892,667,92), (10181,-404,31), (9664,-1702,309), (6138,6162,98),
          (8039,6448,214), (9731,6963,134))
    stand("sapling", (4357,-1604,175), (4612,-1677,222), (4800,-1947,72),
          (5980,-1412,55), (6150,-1447,181), (6743,498,71), (7089,369,261),
          (7412,1908,303), (7466,2364,10), (7835,2610,235), (8115,2584,114),
          (8223,2868,46), (9495,1573,82), (9771,1188,26), (9416,321,38))
    stand("hazel", (4512,-1810,74), (4732,-1673,339), (6155,-1604,90),
          (6091,-1399,358), (7514,2218,101), (7543,2257,18), (7585,2304,308),
          (8413,2835,194), (8334,2789,37))
    # Far horizons beyond the walkable rim. The cards are 2,500 HU
    # from end to end and almost flat on the transverse axis.
    for key, x, y, yaw in ((1,4244,-4576,78), (2,7011,-4514,89),
                           (1,9342,-4358,107), (2,3850,8686,81),
                           (1,6481,8563,67), (2,9056,8567,111)):
        stock(m, land, WOODS+f"tree_pine_card_cluster_0{key}", x, y, yaw, 252,
              solid=0, disableshadows=1, disableselfshadowing=1)


def plant_water(m, land):
    """Storage upstream of the reed bed, and the original octagonal lift.

    The tanks can be seen along three axes from the boiler yard. The old
    brick intake has a locked west door, cast glazing bars on the
    south side and a pair of short salt-stained discharge pipes to the east.
    """
    # The four-legged steel tower is the full-size City 17 asset.
    x, y, z = SIDING
    m.structural((x-221, y-221, -226), (x+221, y+221, z+13), sides(BASE, top=CONC), 32)
    m.prop("props_buildings/watertower_001a", (x, y, z+819), 90)
    m.prop(WASTE+"horizontalcoolingtank04", (x-86, y+333, z+60), 0)
    for dy in (-287, 257):
        pipe(m, "x", x-249, x+120, y+dy, z+35, 13, ZINC, (x-219, x-90, x+63))
        for dx in (-147, 14):
            m.trim((x+dx-11, y+dy-19, z-7), (x+dx+11, y+dy+19, z+25), BASE)
        # Both services turn down through a brick valve pit by the tower.
        # Keep the collars on the pipe, out of its exposed lips.
        for px in (-253, 123):
            m.trim((x+px-20, y+dy-21, z-36), (x+px+20, y+dy+21, z+55), CONC)
            m.trim((x+px-22, y+dy-23, z+55), (x+px+22, y+dy+23, z+61), GRANITE)
    m.finish()

    x, y, z = PUMP
    def base(r):
        a = round(.41421356*r)
        return [(x+u, y+v) for u, v in ((r,a), (a,r), (-a,r), (-r,a),
                                         (-r,-a), (-a,-r), (a,-r), (r,-a))]

    # A whole repeat per panel. The quoins line up with the octagonal
    # edges and the horizontal courses on the diagonal elevations align.
    for low, roof, r, mat in ((-139, 10, 203, BASE), (10, 34, 172, GRANITE),
                              (34, 214, 166, "brick/brickwall031a"), (214, 224, 170, CONC)):
        wall = fit(mat, 512, round(4*(roof-low)))
        m.solids.append(m.prism("xy", base(r), z+low, z+roof, mat, 24, edge=wall))
    m.prop(casting("pump_lantern"), (x, y, z+224), solid=0)
    # Frames are tangent to their own stone reveals. Frame depth keeps
    # every glass face physically separate from putty and heads.
    for i in range(8):
        a = radians(45*i)
        nx, ny = cos(a), sin(a)

        def trim(centre, w, lo, high, inset, depth, mat, glazing=None):
            def xy(u, v):
                return round(x+nx*(166+v)-ny*u, 3), round(y+ny*(166+v)+nx*u, 3)
            l, r = centre-w/2, centre+w/2
            p = (xy(l,inset), xy(l,depth), xy(r,depth), xy(r,inset))
            m.detail.append(m.prism("xy", p, z+lo, z+high, mat, 16,
                                    edge=[mat, mat, glazing or mat, mat]))

        if i in (2, 4):
            # Door to the strainer room, opposite the two drains.
            if i == 4:
                m.trim((x-191, y-51, z+10), (x-166, y+51, z+21), GRANITE)
                trim(0, 74, 21, 144, 0, 8, IRON, fitted_panel("metal/metaldoor005a"))
                for s in (-1, 1):
                    trim(s*42, 10, 21, 144, 0, 14, CONC)
                trim(0, 104, 144, 156, 0, 17, GRANITE)
                m.prop(CITY+"light_cagelight01_on", (x-168, y, z+176), 180, solid=0)
                m.lamp((x-205, y, z+168), (253, 195, 124), 133, 326)
            else:
                trim(0, 62, 94, 166, 0, 4, STEEL, fit("metal/metalshutters001a"))
                for k in range(99, 165, 11):
                    trim(0, 61, k, k+3, 4, 9, ZINC)
            continue
        sill = 97 if i == 0 else 69
        trim(0, 86, sill, 177, 0, 5, IRON, fitted_panel("glass/glasswindow010c"))
        trim(0, 110, sill-9, sill, 0, 15, GRANITE)
        trim(0, 105, 177, 187, 0, 12, "brick/brickwall014a")
        for s in (-1, 1):
            trim(s*47, 8, sill, 177, 0, 10, "brick/brickwall014a")
            trim(s*15, 3, sill, 177, 5, 8, IRON)
        trim(0, 86, 146, 150, 5, 10, STEEL)
    m.finish()

    for j, dy in enumerate((-34, 34)):
        pipe(m, "x", x+166, x+618-j*35, y+dy, z+59, 19, ZINC, (x+181, x+420, x+545))
        def neck(rad):
            return [(x+625-j*35+round(rad*cos(radians(u))),
                     y+dy+round(rad*sin(radians(u)))) for u in range(0, 360, 30)]
        m.detail.append(m.prism("xy", neck(23), POOL-91, z+68, STEEL))
        for h in (z+70, z+31, z-64, POOL+57):
            m.detail.append(m.prism("xy", neck(27), h-3, h+3, IRON))
    for dx in (249, 415):
        m.trim((x+dx-17, y-61, POOL-28), (x+dx+17, y+61, z+40), BASE)
        m.trim((x+dx-22, y-73, z+28), (x+dx+22, y+73, z+41), GRANITE)
    m.finish()
    for dx in (-536, -378, -222):
        m.node(*land.point(x+dx, y, 18))
    m.entity("env_cubemap", (x-232, y+13, z+70), cubemapsize=0)


def escarpment(m, land):
    # Weathered ground under the old cutting and the outside of the
    # main bend. The lowest tongue of each group lands in the vegetation.
    for x, y, family, angle, sink in (
            (2960,3277,"d",228,28), (3170,3521,"b",55,43),
            (3325,3098,"c",73,23), (3609,3331,"g",221,8),
            (3008,-2966,"d",32,51), (2779,-3220,"f",159,35),
            (4577,-3297,"f",313,25), (4720,-3114,"c",95,49),
            (6574,-3343,"b",149,37), (6850,-3410,"d",13,25),
            (8494,-2660,"d",248,31), (9108,-1936,"b",231,14),
            (9442,-1674,"g",16,56), (9504,822,"c",70,12),
            (5699,6804,"e",12,8), (5863,6577,"b",270,27),
            (7775,7112,"e",127,34), (7817,6867,"a",42,31),
            (8293,5906,"c",170,23), (9112,6174,"d",173,24),
            (9432,6025,"f",93,41), (9970,5457,"d",231,41),
            (10142,2214,"d",177,48), (10246,2350,"f",56,22),
            (10276,5062,"f",128,25), (10155,5149,"c",32,51)):
        stock(m, land, WOODS+"rock_coast02"+family, x, y, angle, sink,
              distance=7360)
    for x, y, angle in ((3349,-1947,135), (3848,-1694,308), (4211,-1819,85),
                        (5330,-1599,257), (7306,-109,319), (6055,1278,25),
                        (6515,2111,280), (7539,3386,244), (7691,4775,52),
                        (8501,3292,129), (9058,5170,80), (9803,4792,262)):
        stock(m, land, WOODS+"forestrock_cluster01", x, y, angle, 14, 28,
              distance=2900)
    # The haul road needs a rail only above the soft bank. Leave the
    # northern exit beyond the line of trees open for the wayleave.
    split_rail(m, land, (6824, 2400), ((55,256), (54,256), (52,256), (49,256),
                                      (44,128), (41,256), (36,256)))
