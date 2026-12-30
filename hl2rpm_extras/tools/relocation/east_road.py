"""The eastern road. North is -X, the city wall lies to the west (-Y).

The bend through the freight cutting is a continuous street transition.
Other links on the district plan are out of service until their opposite
banks exist. Each has a physical obstruction and no changelevel entity.
"""
from __future__ import annotations

from math import atan2, cos, degrees, floor, hypot, sin
from architecture import CLIP, ND, SKY, District
from east_fields import (RAIL, SOUTH, WEST, EAST, GATE, CELL,
                         YARD, BED, ROAD, LANE, MILL, DITCH, POWER, ground)
from east_gate import exclusion
from quarry_siding import plant_works
from headway import attach as impound
from crossing_house import cottage
from east_basin import skyline
from east_cuts import fracture, scarp, siding
from east_woods import high_woods, windbreak
from rail_cut import abutment, rail_cut
from railway import CONC, BASE
from terrain import curve
from wayside import plant, stock

TOP = 3136
CP = "props_combine/"
WASTE = "props_wasteland/"
FIR = "props_foliage/"


def city(m):
    # The base is below the camera horizon. The permanent tower lies
    # on the global survey origin, even when seen from the north bank.
    sx, sy = CELL["origin"]

    def p(x,y,z):
        return x,y,-6212+z

    b = m.structural
    for a, c in ((-408,-384),(2624,2648)):
        b(p(-2720,-2984,a), p(2720,2720,c), SKY, 64)
    for a, c in ((-2720,-2696),(2696,2720)):
        b(p(a,-2984,-384),p(c,2720,2624),SKY,64)
    for a, c in ((-2984,-2960),(2696,2720)):
        b(p(-2696,a,-384),p(2696,c,2624),SKY,64)
    m.entity("sky_camera", p(0,0,0), scale=16, fogenable=1, fogblend=1,
             fogcolor="153 169 181", fogcolor2="198 202 194", use_angles=1,
             angles="0 142 0", fogstart=4710, fogend=38528, fogmaxdensity=.79)
    m.prop(CP+"combine_citadel001b", p(round(-sx/16),round(-sy/16),918),
           94, solid=0, kind="dynamic_override", modelscale=.25,
           DisableBoneFollowers=1, disableshadows=1, disableselfshadowing=1)
    skyline(m,-6212)
    # Residential silhouettes, transformer yard and stacks beyond the
    # railway. Keep a gap at the gate sightline below the tower.
    blocks = (("row_industrial_cluster",-1100,387,-10,90),
              ("row_industrial_cluster",-1194,131,-6,91),
              ("row_hill_cluster",-1012,-326,-9,90),
              ("row_res_1",-940,-1266,-12,1),
              ("row_corner_1",-532,-1117,-6,2),
              ("row_upscale",-270,-1112,-8,0),
              ("row_res_1",130,-1186,-12,3),
              ("row_upscale",597,-1242,-7,3),
              ("row_res_2",813,-1129,-6,2),
              ("row_industrial_cluster",1087,-928,-8,16))
    for name,x,y,z,angle in blocks:
        m.prop("props_buildings/"+name, p(x,y,z), angle, solid=0,
               disableshadows=1, disableselfshadowing=1)
    m.prop("props_radiostation/radio_antenna01_skybox", p(-910,-362,1), 42,
           solid=0, disableshadows=1, disableselfshadowing=1)


def envelope(m, g):
    b = m.structural
    start, end = abutment(m, "road", TOP)
    b((RAIL,WEST,-592), (SOUTH,EAST,-560), ND, 64)
    b((RAIL,WEST,TOP), (SOUTH,EAST,TOP+24), SKY, 64)
    for lo,hi in ((WEST-24,WEST),(EAST,EAST+24)):
        b((RAIL-24,lo,-592),(SOUTH+24,hi,TOP+24),SKY,64)
    b((SOUTH,WEST,-592),(SOUTH+24,EAST,TOP+24),SKY,64)
    for lo,hi in ((WEST,start),(end,EAST)):
        b((RAIL-24,lo,-592),(RAIL,hi,TOP+24),SKY,64)

    # Seal with the structural shell above. Sink these solid cores in
    # banks to obstruct visibility below the crest. Take the minimum of
    # every overlapping triangle's corners, even across curved sections.
    def core(l,a,r,b):
        bins = g.BIN
        height = min(z for i in range(floor(l/bins),floor(r/bins)+1)
                     for j in range(floor(a/bins),floor(b/bins)+1)
                     for t in g.faces.get((i,j),()) for _,_,z in t)
        top = floor((height-32)/32)*32
        m.structural((l,a,-560),(r,b,top),ND,64)
    for span in ((RAIL,-12288,-11400,3008),(-11400,-2864,-9436,2450),
                 (-9392,-1140,-7960,1330),(RAIL,8490,-9450,10260),
                 (-10138,7556,-8368,8490),(-8448,9728,-6416,12108),
                 (-8314,-9540,-6896,-7400),(-3680,7168,-2288,7840),
                 (3820,8340,5888,11610),(9380,6452,11712,10120),
                 (10392,-2112,11840,883),(6464,-8930,8544,-7296),
                 (-3420,-6150,-2710,-5248),(SOUTH-954,1500,SOUTH,10110)):
        core(*span)
    # Clip on the reverse slopes, past the last trees. Do not put a
    # straight fence across the freight entrance or the open meadow.
    for x,y,r,v in ((RAIL,WEST,RAIL+138,start), (RAIL,end,RAIL+138,EAST),
                    (RAIL,WEST,SOUTH,WEST+646),(SOUTH-328,WEST,SOUTH,EAST),
                    (RAIL,EAST-288,SOUTH,EAST)):
        m.trim((x,y,-490),(r,v,TOP),CLIP,64)
    m.finish()


def line(m, g):
    # Sole centres are 204.5 HU off either local axis. The reference
    # tower is a studio prop with its own four legs and collision.
    x1,y1,_ = POWER[0]
    x2,y2,_ = POWER[1]
    heading = atan2(y2-y1,x2-x1)
    c,s = cos(heading),sin(heading)
    for i, (x,y,z) in enumerate(POWER):
        m.prop(WASTE+"powertower01", (x,y,z+784), degrees(heading))
        for u,v in ((-204,-204),(204,204),(204,-204),(-204,204)):
            a,b = round(x+u*c-v*s),round(y+u*s+v*c)
            base = min(z-14,floor(g.height(a,b))-16)
            m.trim((a-26,b-26,base),(a+26,b+26,z+18),BASE)
            m.trim((a-22,b-22,z+18),(a+22,b+22,z+24),CONC)
        for j,height in enumerate((146,335,507)):
            for k,arm in enumerate((-191,191)):
                prefix = f"es_lattice{j}{k}_"
                stop = i == len(POWER)-1
                m.entity("keyframe_rope" if stop else "move_rope",
                         (round(x-arm*s),round(y+arm*c),z+784+height),
                         targetname=prefix+str(i), NextKey="" if stop else prefix+str(i+1),
                         Slack=66, Type=0, Subdiv=3, RopeMaterial="cable/cable",
                         Width=2.3, TextureScale=1, Collide=0)
    m.finish()


def lane_wear(m, g):
    sections = []
    for x in (RAIL,-13348,-13000,-12620,-12240,-11860,-11400,-11000,-10560,
              -10123,-9830,-9570,-9170,-8760,-8432,-8070,-7726,-7392,-7060,
              -6718,-6350,-5970,-5634,-5244,-4870,-4496,-4078,-3616,-3248,
              -2820,-2412,-2136,-1880,-1610,-1260,-1016,-684,-368):
        slope = (curve(x+4,LANE)-curve(x-4,LANE))/8
        w = (151+6*cos(x/505))/hypot(1,slope)
        sections.append((x,curve(x,LANE),w*slope,-w))
    g.wear(m, sections, "overlays/road_dirt_01b", advance=311, fade=4224)
    # Both ruts stay on the grade. They die into the cinders in front of
    # the broken wagon, leaving the rail and stock clear of projections.
    tracks = []
    for x in (*range(338,13261,348),13489):
        slope = (curve(x+3,MILL)-curve(x-3,MILL))/6
        w = (139+9*sin(x/641))/hypot(1,slope)
        tracks.append((x,curve(x,MILL),w*slope,-w))
    g.wear(m,tracks,"overlays/road_dirt_01b",advance=316,fade=4096)


def walking(m,g):
    # Keep consecutive arcs close enough for a human hull to move between
    # them even on a blind bend. Branches physically join at their ends.
    used = []

    def add(x,y):
        if any((x-a)**2+(y-b)**2 < 122**2 for a,b in used):
            return
        used.append((x,y))
        m.node(*g.point(x,y,6))

    for y in range(-11454,12720,179):
        x = round(curve(y,ROAD))
        for lane in (-104,104):
            # The abandoned van and the lead car fill the outbound lane.
            if lane < 0 and y < -11096:
                continue
            add(x+lane,y)
    for x,y in ((112,-11050),(111,-11295),(138,-11522),(148,-11730),
                (145,-11940),(199,-12158),(366,-12212),(511,-12258),
                (689,-12263),(851,-12230),(866,-12052),(871,-11806),
                (856,-11603),(829,-11398),(784,-11123)):
        add(x,y)
    for x in range(RAIL+88,-128,165):
        add(x,round(curve(x,LANE)))
    for x in range(260,13624,171):
        add(x,round(curve(x,MILL)))
    for y in range(-10322,5364,142):
        add(round(curve(y,DITCH)),y)
    for x,y in ((-13156,YARD),(-9986,4922),(-7273,5790),(-4492,4532),
                (-121,4120),(-438,-5873),(608,-11353),(1034,9810),
                (6384,4854),(5728,-2207),(10946,-3710),(-5360,-1467)):
        m.entity("env_cubemap",g.point(x,y,82),cubemapsize=0)


def air(m,g):
    m.entity("info_player_start", (RAIL+93,YARD,BED+4), angles="0 0 0")
    m.entity("light_environment", (RAIL+93,YARD,BED+328), angles="0 142 0", pitch=-47,
             _light="255 226 181 552", _ambient="170 196 231 137", _lightHDR="-1 -1 -1 1",
             _ambientHDR="-1 -1 -1 1", _lightscaleHDR=1, _AmbientScaleHDR=1, SunSpreadAngle=3)
    m.entity("env_tonemap_controller", (RAIL+94,YARD+78,BED+164), targetname="city_tone")
    m.entity("env_fog_controller", (RAIL+116,YARD+78,BED+164), fogenable=1, fogstart=2870, fogend=15584,
             fogmaxdensity=.91, fogcolor="153 169 181", fogcolor2="198 202 194",
             use_angles=1, angles="0 142 0", farz=20224, spawnflags=1)
    for x,y,r,scene in ((-11954,5659,2884,"light_forest"),(-8268,4428,2536,"light_forest"),
                        (-4380,384,3546,"frogpond"),(-2930,6069,4435,"light_forest"),
                        (-1917,-4726,4091,"light_forest"),(4696,-3416,4860,"light_forest"),
                        (6852,5446,4422,"light_forest"),(3484,9010,6172,"light_forest")):
        m.entity("env_soundscape",g.point(x,y,120),radius=r,soundscape="ep2_forest."+scene)


def approach(m,g):
    # Forced perspective through the cut. Rough limestone faces run under
    # the east rail bank and the first opening looks across the low meadow.
    def clump(kind,*points):
        plant(m,g,kind,*points)
    # Coast cliff modules have a sawn top intended to continue into a
    # rock wall. Use fully rounded, rootable EP2 field rocks here.
    for model,x,y,yaw,sink in (
            ("xlarge02",-13198,4945,310,42),("xlarge01",-12974,5000,57,34),
            ("large03",-12730,4920,103,23),("large02",-12594,4867,153,17),
            ("xlarge03",-11618,4099,1,24),("large03",-11455,3995,36,28),
            ("xlarge02",-12068,6266,34,32),("xlarge03",-11857,6356,116,36),
            ("large03",-11792,6478,342,21),("large02",-11711,6751,317,23),
            ("xlarge01",-10383,5834,32,39),("large01",-10238,6088,151,17),
            ("large02",-9220,6878,170,16),("xlarge03",-9086,6722,70,28),
            ("xlarge02",-8955,6612,15,47),("large01",-7943,7931,135,21)):
        stock(m,g,"cliffs/rocks_"+model,x,y,yaw,sink,44,distance=4450)
    for x,y,j,yaw in ((-13375,6085,2,65),(-13190,6137,1,128),
                      (-12685,5114,1,27),(-12472,5084,2,34),(-12215,5168,1,341),
                      (-11982,6120,1,331),(-11793,6071,2,45),(-11572,6054,1,214),
                      (-11292,4960,2,58),(-10510,5414,2,273),(-10319,5522,2,46),
                      (-10280,3927,1,324),(-8632,4894,2,206),(-7284,6481,2,42),
                      (-7132,6380,1,307),(-5742,6016,2,301),(-4889,4184,1,293)):
        stock(m,g,FIR+f"forestrock_cluster0{j}",x,y,yaw,22,27,distance=3524)
    # Trees on the shoulder give the first reveal of the hay fields and
    # the double row of conductors. Keep the crowns off the entrance.
    clump("tower",(-13111,6252,64),(-12321,4611,203),(-12148,6482,314),
          (-11014,6324,48),(-10752,4251,13),(-8630,6574,280))
    clump("fir",(-13034,5088,73),(-12747,6477,319),(-12476,6365,141),
          (-12085,4936,227),(-11669,4731,210),(-10993,5800,71),
          (-10651,5443,310),(-10021,6047,167),(-9752,5893,218),
          (-9445,6186,82),(-9207,4491,242),(-8187,6649,222),(-7481,6772,336))
    clump("spruce",(-12754,4608,95),(-12985,6583,65),(-12485,6097,217),
          (-11677,6710,223),(-11401,5854,228),(-10766,4551,171),
          (-10372,4292,133),(-10206,3902,27),(-9019,3980,148),(-8803,6104,53))
    clump("sapling",(-12931,6357,71),(-12761,5124,322),(-12617,5221,42),
          (-12327,6032,211),(-12188,6236,137),(-11690,4541,50),(-11245,6041,66),
          (-10694,5618,201),(-10339,4601,310),(-9420,5736,130),(-8630,6152,45))
    clump("hazel",(-13415,5330,17),(-13342,5288,249),(-13269,6086,42),
          (-12543,6042,115),(-12452,5947,321),(-12060,5050,212),(-11865,4874,171),
          (-11479,6038,113),(-10989,4818,232),(-9705,5351,237),(-9537,5396,93))
    clump("fern",(-13082,5218,34),(-13045,5250,137),(-12671,6010,132),
          (-12007,5030,74),(-11786,5924,317),(-10816,4662,103),(-10667,5397,48))
    clump("snag",(-13345,5042,148),(-12108,5991,195),(-11477,4750,95),
          (-9137,6006,265),(-8459,4813,320),(-7786,6368,160))
    clump("old",(-7980,5192,34),(-6745,6281,268),(-6165,6031,305),
          (-5544,5567,149),(-5286,5353,61),(-5025,3978,273),(-3446,5212,311))


def east_road():
    m = District("sky_day01_04")
    city(m)
    rail_cut(m,"road")
    g = ground(m)
    envelope(m,g)
    lane_wear(m,g)
    line(m,g)
    approach(m,g)
    exclusion(m,g)
    high_woods(m,g)
    windbreak(m,g)
    fracture(m,g)
    siding(m,g)
    scarp(m,g)
    plant_works(m,g)
    walking(m,g)
    cottage(m,g)
    impound(m)
    air(m,g)
    return m
