"""Field survey for the east road, measured from the industrial rail abutment.

Local X points south, local Y east. The painted centre line is the neutral
axis of the paved road. It is sampled in *station* coordinates to keep the
asphalt, two verges and the camber on the same continuously bending sheet.
Dirt tracks, power foundations, the shelter and NPCs use physical XY.
"""
from __future__ import annotations

from math import cos, exp, hypot, sin
from architecture import Surface
from doorways import atlas
from rail_cut import survey
from terrain import Ground, curve, ramp
from wayside import CUTTING, SCREENINGS

RAIL, YARD, BED = survey("road")
CELL = atlas()["cells"]["road"]
_, WEST, SOUTH, EAST = CELL["local_bounds"]
OUTLETS = {e["id"]: tuple(e["xy"]) for e in CELL["links"]}
GATE = OUTLETS["t10"][0]
SUMMIT = OUTLETS["t14"][0]
# Junction with the coke works. Level for a few metres on both sides
# of the crossroads. The 512 HU mounted highway has two dirt verges.
MEET = 4112
ROAD = ((WEST,GATE,0), (-11008,GATE,0), (-8192,-95,-.339),
        (-5832,-743,0), (-2848,-84,.24), (-878,87,-.077),
        (2238,-315,.185), (MEET,0,0), (5460,0,0), (8180,856,.32),
        (10112,1124,0), (12640,SUMMIT,0), (EAST,SUMMIT,0))
PROFILE = ((WEST,64,0), (-10624,64,0), (-7410,212,0), (-3800,63,-.055),
           (-1250,15,0), (MEET,57,.006), (5945,89,.042),
           (9320,348,.036), (11340,385,0), (13024,276,-.023), (EAST,256,0))
LANE = ((RAIL,YARD,0), (-13034,YARD,0), (-11504,5350,-.44),
        (-9996,4891,0), (-8666,5353,.63), (-7444,5885,0),
        (-5918,5242,-.76), (-4385,4528,-.16), (-2475,4747,.23),
        (-1846,4825,0), (-447,MEET,-.18), (0,MEET,0))
LIFT = ((RAIL,BED,0), (-13168,BED,0), (-10152,229,.026),
        (-9460,241,0), (-7804,175,-.06), (-5218,5,-.023),
        (-4680,-1,0), (-3020,24,.027), (-812,52,0), (0,51,0))
# The old drainage inspection path runs down the narrow valley towards
# the wall. Follow it from the clearing to bypass the exposed junction.
DITCH = ((-10340,44,0), (-8760,-1940,-1), (-6580,-3872,-.45),
         (-4014,-4574,0), (-1770,-3982,.21), (-162,-4156,-.42),
         (2718,-5250,-.21), (5720,-5568,-.13))
# A spoil road over the other ridge. Its exterior connection stays closed
# where a derailed consist spans the quarry arch at the map boundary.
MILL = ((-320,-2640,0), (2610,-2864,-.07), (4420,-2607,.37),
        (6816,-2006,0), (8410,-2400,-.46), (10300,-3460,-.56),
        (12280,-3936,0), (SOUTH,-3936,0))
# Along the utility easement, from the ridge to the hay meadows.
POWER = ((-10416,1780,353), (-8420,3454,278), (-6424,5128,80),
         (-4428,6802,127), (-2432,8476,227), (-436,10150,398),
         (1560,11824,388), (3556,13498,426))
# Roadside uses. Leave a shallow gravel apron at each site.
SITES = {
    "weigh": (-9620,4268,254,392,284),
    "mill": (-5930,-2238,35,465,389),
    "halt": (-628,4017,54,200,138),
    "hay": (6280,4940,176,674,507),
    "bend": (3740,-2126,128,372,278),
}
PADS = (*SITES.values(), *((x,y,z,225,225) for x,y,z in POWER))
DUST = "nature/blendgrassdirt01"
PAVING = "concrete/blendroad_broken01"


def centre(y):
    return curve(y, ROAD)


def offset(x, y):
    # Fade the lateral excursion before the surveyed masonry and border.
    return x+centre(y)*ramp(9664,1192,abs(x))


def distance(x, y, profile):
    slope = (curve(x+10,profile)-curve(x-10,profile))*.05
    return abs(y-curve(x,profile)) / hypot(1,slope)


def spot(x, y, u, v, w, d):
    return max(abs(x-u)-w, abs(y-v)-d)


def swell(x, y):
    # Glacial terrace and lower south-facing farms. Walkable crest north of
    # the works and a second lee hollow just below the old elevated road.
    z = (116 + 70*sin((x+y)/1607) + 61*cos(x/987-y/1333) - 52*sin(y/1782)
         + 32*sin(x/664+y/528) + 29*cos(x/380-y/672)
         + 13.5*cos(x/286+y/302) + 7.6*sin(x/155-y/210))
    def bank(u, v, w, d):
        return exp(-(((x-u)/w)**2+((y-v)/d)**2))
    z += (668*bank(-11270,1632,2900,2260) + 458*bank(-8490,748,2656,3106)
          + 494*bank(-9980,8560,3834,1922) + 264*bank(-8620,6969,1376,1510)
          + 409*bank(-6514,10147,3200,2567) + 452*bank(-8493,-8004,3123,3925)
          + 195*bank(-3026,7490,1984,1639) + 191*bank(-2340,-5790,2240,2476)
          + 388*bank(4610,10272,3147,3861) + 554*bank(10710,8059,2448,3464)
          + 365*bank(11411,-454,2106,3460) + 547*bank(7750,-8060,2952,2270)
          + 247*bank(4046,-5781,1467,2368) - 154*bank(-5486,324,3210,5614))
    # Low enclosing banks let the player look past, rather than walk
    # into, a sky brush. Leave a break for each surveyed way through.
    irregular = 63*sin(x/402)+74*cos(y/527)+27*cos((x+y)/213)
    z += (490+irregular) * max(
        ramp(RAIL+1820,RAIL+146,x)*ramp(600,1850,abs(y-YARD)),
        ramp(SOUTH-2410,SOUTH-415,x)*ramp(453,1430,abs(y+3936)),
        ramp(EAST-2238,EAST-286,y)*ramp(613,1746,abs(x-SUMMIT)),
        ramp(WEST+3850,WEST+1000,y)*ramp(1728,3866,abs(x-GATE)))
    return z


def shape(u, y):
    x = offset(u, y)
    z = swell(x,y)

    def grade(level, influence):
        nonlocal z
        z += (level-z)*influence

    # The unpaved service paths are shallow ruts in the bank.
    d = distance(y,x,DITCH)
    if -10560 < y < 5880:
        floor = 5+28*sin(y/1582)+7*cos(y/570)
        grade(floor+.039*d, ramp(1636,132,d)*ramp(-10560,-9144,y)*ramp(5880,4460,y))
    if x > -260:
        d = distance(x,y,MILL)
        grade(77+69*cos(x/1863)+d*.052, ramp(1430,212,d)*ramp(-260,1293,x))
    if x < 0:
        d = distance(x,y,LANE)
        height = curve(x,LIFT)
        grade(height+.032*d, ramp(1488,195,d))
        grade(height-.027*min(d,154)+.48*sin(x/89+y/61), ramp(275,134,d))
        grade(BED, ramp(RAIL+642,RAIL+349,x)*ramp(580,266,abs(y-YARD)))
        grade(442+24*sin(y/414), ramp(RAIL+880,RAIL+140,x)*ramp(384,1272,abs(y-YARD)))
    # Traditional drainage ditch either side of a crowned two-lane road.
    # The ditch stops at junctions and gives way to a level concrete splay.
    d = abs(u)
    splay = min(ramp(191,580,abs(y-MEET)), ramp(245,510,abs(y+2640)),
                ramp(-11128,-9100,y), ramp(13250,12368,y))
    deck = curve(y,PROFILE)
    grade(deck+19*sin(y/441+u/310), ramp(2240,302,d))
    grade(deck-5-34*splay*exp(-((d-388)/118)**2),ramp(763,448,d))
    grade(deck-6*(d/256)**1.39, ramp(382,256,d))
    grade(64, ramp(-10332,-11322,y)*ramp(2558,1346,abs(x-GATE)))
    for px,py,h,w,b in PADS:
        if abs(px-x)<w+688 and abs(py-y)<b+688:
            grade(h,ramp(688,0,spot(x,y,px,py,w,b)))
    # The ring road fails just before its central support. At either end,
    # the old concrete deck disappears into a retained bank. The collapsed
    # part and the wash below it have forced traffic off the paving.
    if y > 12400:
        u = x-SUMMIT
        span = abs(u)
        peg = ramp(12532,13228,y)
        grade(261-10*min(1,span/746), peg*ramp(1660,1012,span))
        wing = ramp(1028,1605,span) * ramp(2648,1778,span) * ramp(1200,194,abs(y-13554))
        grade(495+47*sin(x/594),wing)
        grade(248+22*sin(x/124)+46*cos(y/86-x/274),
              ramp(13248,13572,y)*ramp(1162,366,span)*.41)
        # Catch the skyline behind the fallen deck, including when the
        # player comes around from either unpaved shoulder.
        h = 502 + 86*sin(x/295) + 73*cos(x/473+y/240) + 38*cos(x/124)
        grade(max(z,h),ramp(13625,14265,y)*ramp(2166,1184,span))
    if x > 11000 and -5810 < y < -1270:
        # Carved ledge for the ladder and its lower dismount. Preserve
        # the steep ground immediately behind the former screen house.
        grade(352,ramp(314,-26,spot(x,y,11854,-2725,207,173)))
        # The freight stack and portable generating plant sit level.
        # Lose the spoil apron into the old slopes before the fence.
        grade(138,ramp(553,0,spot(x,y,13158,-4094,526,419)))
        # Two unequal spoil tips. The haul road passes through the saddle,
        # clear of both. Do not lift the track bed or bury the trestles.
        for a,b,r,d,h in ((11950,-1921,750,536,226),(12841,-4952,490,421,144)):
            t = hypot((x-a)/r,(y-b)/d)
            grade(z+h*(.94+.06*sin(x/40+y/72)),ramp(1,.18,t))
    if x > 12352:
        # The quarry freight pair occupies two parallel, level 70 HU
        # gauges. Stop the track in steep banks beyond the last wagons.
        d = abs(y+3936)
        grade(138,ramp(1012,316,abs(x-13884))*ramp(2206,1416,d))
        h = 489 + 82*sin(y/362) + 45*sin(y/119) + 72*cos(x/168-y/412)
        # Blasting has left short shelves and a V between the two cuts.
        # Preserve both the siding and the narrow track inspection walk.
        cut = (58*sin(y/90+x/166) + 25*sin(y/57-x/72)
               - 117*exp(-((y+4401)/176)**2) + 97*exp(-((y+2741)/264)**2))
        grade(max(z,h+cut),ramp(14108,14581,x)*ramp(2120,870,d))
    return x, y, z


def ground(m):
    # A dedicated 64 HU cross-section for the road, 96..196 elsewhere.
    xs = [RAIL,-12800,-11776,-10752,-9728,-8704,-7680,-6656,-5632,-4608,
          -3584,-2560,-1536,-768,-256,256,768,1536,2560,3840,5120,6400,
          7680,8960,10240,11520,12800,13824,SOUTH]
    ys = [WEST,-13312,-12288,-11264,-10240,-9216,-8192,-7040,-5888,-4736,
          -3584,-2560,-1536,-512,512,1536,2560,3328,4096,4864,5632,6400,7168,
          8192,9344,10496,11648,12800,13824,EAST]

    def asphalt(u,y):
        x = offset(u,y)
        distress = (.36+.25*sin(x/513+y/459)+.23*cos(y/123-u/218)
                    + .08*sin(x/55-y/61)+.09*cos(y/316))
        return distress*ramp(-12200,-8790,y) + .22*ramp(10752,12544,y)

    def brush(u,y):
        x = offset(u,y)
        # Match the mud at the very edge of the asphalt and carry the
        # shoulder into the verge. Widen it on the approach to the T.
        margin = ramp(432+39*cos(y/298),268,abs(u))
        a = .23+.19*sin(x/457+y/556)+.17*cos(y/188-x/212)+.14*cos(x/74+y/227)
        if x < 0:
            d = distance(x,y,LANE)
            a = max(a,ramp(226+31*sin(x/189),96,d)*(.82+.12*cos(x/298)))
        if -10350 < y < 5630:
            a = max(a,ramp(163,20,distance(y,x,DITCH))*.83)
        if x > -256:
            a = max(a,ramp(258,62,distance(x,y,MILL))*.85)
        for px,py,_,w,b in SITES.values():
            a = max(a,.76*ramp(304,-44,spot(x,y,px,py,w,b)))
        if y > 13580:
            a = max(a, .67*ramp(13580,13930,y))
        if x > 13000:
            a = max(a, .96*ramp(438,159,abs(x-13884)))
        return max(margin,a)

    def quarry(x,y):
        # Every boundary with the regular meadow shares its grass phase.
        if x >= -10752 or y in (3328,7168):
            return 0
        return (.73+.21*cos(y/186-x/424))*ramp(-10752,-12032,x)*ramp(2101,3153,abs(y-YARD))

    def spoil(x,y):
        # A once broad apron has grassed over in narrow tongues. Keep
        # the sleeper beds, loader and actual tyre lines largely bare.
        if x <= 10240 or y in (-5888,-1536):
            return 0
        d = distance(x,y,MILL)
        edge = ramp(10240,11100,x)*ramp(-5888,-5401,y)*ramp(-1536,-2200,y)
        apron = ramp(1129,441,d)*ramp(11130,12640,x)
        wear = .81+.095*sin(x/153-y/137)+.092*cos(x/88+y/56)
        shed = ramp(487,-57,spot(x,y,11917,-2520,197,183))
        tip = ramp(638,165,hypot(x-12841,y+4952))
        track = ramp(596,105,abs(x-13884))
        # The south bank stays dark beneath the upright rock faces,
        # with small fans of washed stone trailing down to the track.
        shale = ramp(14124,14440,x)*ramp(14652,14349,x)
        track = max(track,shale*(.74+.18*cos(y/61-x/79)))
        return edge*max(.96*track,(.24+.66*ramp(280,56,d))*wear,
                        apron*wear,tip*1.14,.81*shed)

    def finish(l,r,a,b):
        if l == -256 and a < 13824:
            return Surface(PAVING,.5,.5,sx=512), asphalt, 32
        if l >= 10240 and a >= -5888 and b <= -1536:
            return Surface(SCREENINGS,.315,.315),spoil,40
        mat = DUST+"_noprop"
        if r <= -10752 and (b <= 3328 or a >= 7168):
            return Surface(CUTTING,.315,.315), quarry, 64
        # Native detail sprites are expensive and limited to 65535 in
        # the shared game lump. Use the forest floor on the margins that
        # actually receive litter. Leave the hayfield and gravel routes
        # free for hay swaths, shrubs and low deliberate ground cover.
        x,y = (l+r)/2,(a+b)/2
        if ((-12416 < x < -7360 and 3460 < y < 7620 and
             distance(x,y,LANE) > 622 and abs(y-4420)+abs(x+9560) > 887)
            or (-5632 < x < -2560 and -7936 < y < 3160 and distance(y,x,DITCH) > 511)
            or (2560 < x < 10440 and -4830 < y < -1068 and distance(x,y,MILL) > 634)
            or (1730 < x < 5640 and 7100 < y < 11628)
            or (6300 < x < 10420 and 6170 < y < 8950)):
            mat = DUST
        # Avoid an alpha discontinuity on the border of the rock face.
        def dirt(x,y):
            if x >= 10240 and -5888 <= y <= -1536:
                return 0
            if x <= -10752 and (y <= 3328 or y >= 7168):
                return 0
            return brush(x,y)
        return Surface(mat,.315,.315), dirt, 48 if abs(l+r) < 4800 or 2610 <= a <= 6550 else 64

    return Ground(m,xs,ys,shape,finish)
