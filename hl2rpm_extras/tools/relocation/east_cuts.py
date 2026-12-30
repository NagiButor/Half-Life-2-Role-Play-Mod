"""The ring-road fracture and the silenced quarry siding.

These are the two interrupted routes on the eastern sheet. Leave space
to reopen the onward road and the south grade crossing in later cells.
"""
from math import atan2, cos, degrees, radians, sin
from east_fields import SUMMIT
from railway import BASE, CONC
from wayside import plant, stock, split_rail

RAIL = "props_trainstation/"
CITY = "props_c17/"
DEBRIS = "props_debris/"


def fracture(m,g):
    # The deck runs north/south across the approach. Two intact sections
    # end in the old embankments. The lower, rolled section has punched
    # into the near carriageway and left a crawl space by the south pier.
    x,y = SUMMIT,13522
    for shift,h in ((-1128,414),(1064,410)):
        m.prop(CITY+"overpass_001a",(x+shift,y,h),270)
        for dx in (-32,480):
            mid = x+shift+dx
            if abs(mid-x) > 1510:
                continue
            m.trim((mid-73,y-121,169),(mid+73,y+121,h-161),BASE)
            m.trim((mid-69,y-111,h-161),(mid+69,y+111,h-150),CONC)
    m.prop(CITY+"overpass_001b",(x,y+68,355),270)
    m.finish()
    # A long scar runs along the torn expansion joint. The aggregate is
    # concentrated below it. Keep the opposite shoulder free to walk.
    for part,a,b,angle,dz in (
            ("walldestroyed09g",-484,-212,78,22),
            ("walldestroyed09e",-703,-127,147,21),
            ("walldestroyed09f",379,-107,337,28),
            ("concrete_floorpile01a",-413,-374,45,3),
            ("concrete_floorpile01a",-157,-191,141,2),
            ("concrete_floorpile01a",226,-264,22,2),
            ("broken_pile001a",115,-274,24,3),
            ("concrete_chunk06c",-298,-431,33,3),
            ("concrete_chunk06d",128,-326,174,19),
            ("concrete_chunk07a",-477,-475,74,5),
            ("concrete_chunk07a",-235,-382,25,6),
            ("concrete_chunk08a",91,-299,63,3),
            ("concrete_chunk03a",-137,-242,244,1),
            ("concrete_chunk03a",-444,-412,77,1),
            ("concrete_chunk01c",182,-398,263,2)):
        if part.startswith("concrete_chunk"):
            # The chunks have physics-only prop_data. Give them room
            # to settle against the tilted slab and the angled road.
            m.prop(DEBRIS+part,g.point(x+a,y+b,40 if part.endswith("6d") else 19),
                   angle,kind="physics",fademindist=1038,fademaxdist=1496)
            continue
        stock(m,g,DEBRIS+part,x+a,y+b,angle,-dz,19,
              distance=4670 if part.startswith("wall") else 1940,
              solid=6 if part.startswith("wall") else 0)
    for a,b,h in ((-171,-639,82),(-58,-655,87),(55,-647,98),(171,-636,92)):
        # Roll is the grade along the long axis of the barrier.
        u,v=x+a,y+b
        dx,dy = -sin(radians(h))*54,cos(radians(h))*54
        l,r = g.height(u-dx,v-dy),g.height(u+dx,v+dy)
        m.prop(CITY+"concrete_barrier001a",(u,v,round((l+r)*.5-3)),
               angles=(0,h,round(degrees(atan2(r-l,108)),2)))
    plant(m,g,"old",(213,12335,63),(-965,11867,82),(1662,12574,221))
    plant(m,g,"snag",(1014,13126,109),(-242,12856,15),(-675,13217,166))
    plant(m,g,"hazel",(981,13042,72),(1051,13098,332),(-315,12912,52),
          (83,13308,19),(-528,12404,200),(1615,12528,274),(1871,13156,1))
    plant(m,g,"sedge",(1079,13124,328),(-461,12998,210),(-230,12886,73),
          (82,12638,244),(896,13058,124),(164,13236,24),(661,13193,56))
    # Ash and conifer belts on the high banks frame the opening.
    plant(m,g,"fir",(-1444,12838,305),(-1292,12699,37),(-1658,12155,172),
          (-2063,12663,167),(-1966,13177,147),(-2336,13310,29),(-1975,13566,194),
          (-2507,12188,205),(-3070,12680,52),(-2883,11910,31),
          (2313,13369,19),(2471,13056,193),(2702,12770,39),(2551,12567,34),
          (2731,12310,171),(3077,12350,92),(3822,10826,26))
    plant(m,g,"spruce",(-1617,12677,107),(-1124,11960,222),(-1413,11316,101),
          (-1977,11618,19),(-1702,11735,26),(-2440,12533,35),(-2751,12998,44),
          (2627,12004,93),(2856,11732,193),(2982,12741,205),(3332,11641,38))
    plant(m,g,"sapling",(-1154,12567,231),(-980,12450,133),(-836,12624,121),
          (1863,12459,174),(2162,12466,44),(2014,11812,341),(2115,11783,51))


def siding(m,g):
    # Two 70 HU gauges, 192 between centres. The rail heads are at
    # track origin +8. Keep the wheel sets at the correct rail height.
    x,y = 13884,-3936
    for off in (-1024,0,1024):
        m.prop(RAIL+"traintrack001c",(x,y+off,144),90)
    for n in (-2,-1,0,1,2):
        damaged = n == 0
        m.prop(RAIL+("train_boxcar_damaged" if damaged else "train_boxcar"),
               (x+96,y+578*n,153 if damaged else 152),180 if n in (-1,2) else 0)
    # The broken wagon in front has lost both bogies. The slipped
    # end is on the quarry side of the rail, opposite the signal.
    m.prop(RAIL+"boxcar2_damaged1",(x-128,y-40,149),101)
    for n in (-2,-1,1,2):
        m.prop(RAIL+("boxcar2" if n < 0 else "boxcar"),
               (x-96,y+446*n,154),90 if n in (-1,2) else 270)
    for sign in (-1,1):
        m.prop(RAIL+"light_signal001b",(x-215,y+sign*305,233),180)
        for u in (246,414):
            stock(m,g,"cliffs/rocks_xlarge0"+str(1+int(u==414)),
                  x-u,y+sign*(925+u),-sign*26,33,47,distance=5164)
    m.prop(RAIL+"tracksign03",(x-268,y-252,190),180)
    # Last fence returns follow the uneven bank. The gate gap is kept
    # open so the wagon can be searched from either side of the road.
    split_rail(m,g,(x-302,y+462),[(157,256),(168,512),(152,256)])
    split_rail(m,g,(x-316,y-431),[(202,256),(187,512),(199,256)])
    plant(m,g,"lime",(12248,-2197,201),(13283,-2242,174),(12692,-1897,63),
          (11501,-2956,289),(12427,-5103,142),(11818,-4743,106),(12086,-4897,251))
    plant(m,g,"old",(13356,-4781,44),(13034,-5215,176),(12647,-2394,306))
    plant(m,g,"fir",(13216,-2511,339),(13500,-2230,123),(11476,-2415,72),
          (13539,-5409,40),(13249,-5639,83),(12878,-5884,260),(13947,-6045,188),
          (12966,-6492,265),(12236,-5650,106),(11613,-5914,196))
    plant(m,g,"hazel",(13603,-3319,279),(13553,-3244,98),(13514,-3234,22),
          (13497,-4654,130),(12414,-4658,11),(12213,-4836,52),(12114,-3122,121))
    plant(m,g,"sedge",(13611,-4307,210),(13562,-4523,263),(13511,-4621,22),
          (13608,-3252,46),(13253,-3012,96),(12541,-2764,62),(12322,-3337,250))


def scarp(m,g):
    """A disused andesite cut behind the second line, seen across the trains.

    The taller outcrop breaks just north of the loader. A lower cascade
    leads the eye towards the abandoned signal. Leave a daylight notch
    above the fallen van, and the inspection strip on the east rail.
    """
    # These mined faces are split through the foot. Use a fixed socket
    # elevation on the 138 HU bench, with the open back inside the bank.
    for profile,x,y,h,yaw in (
            ("02c",14365,-3306,328,195),
            ("02b",14312,-3663,353,-7),
            ("03c",14215,-3980,258,202),
            ("03a",14334,-4246,270,148),
            ("02c",14364,-4733,292,17),
            ("03c",14249,-4957,232,237),
            ("03a",14282,-2851,260,41)):
        m.prop("props_wasteland/rockcliff_cluster"+profile,(x,y,h),yaw)
    # Tumbled blocks below the cut. Weathering and the roots of the
    # first shrubs follow the joints, away from the sunny track bed.
    for profile,x,y,yaw,depth in (
            ("xlarge02",14189,-3472,212,38),
            ("large01",14129,-3369,39,18),
            ("large02_veg",14164,-3626,101,22),
            ("large01",14165,-4143,249,29),
            ("xlarge03",14227,-4357,155,39),
            ("large03_veg",14144,-4429,105,28),
            ("xlarge01",14175,-4769,61,32),
            ("large02",14134,-4854,310,21),
            ("large01_veg",14221,-5274,239,29)):
        stock(m,g,"cliffs/rocks_"+profile,x,y,yaw,depth,37,distance=4520)
    plant(m,g,"fir",(14453,-2586,196),(14307,-2454,30),
          (14512,-2826,184),(14510,-4596,47),(14447,-5268,259),
          (14161,-5695,115),(13872,-5841,79))
    plant(m,g,"spruce",(14085,-2089,22),(14464,-2231,178),(14522,-3147,331),
          (14436,-4338,260),(14318,-5531,171),(14503,-4982,342),
          (14399,-5950,7),(14132,-6122,177))
    plant(m,g,"cedar",(14177,-2282,23),(14540,-3790,112),(14527,-3962,185),
          (14191,-5136,261),(14211,-5362,106),(13788,-5738,34),
          (13827,-2195,83))
    plant(m,g,"sapling",(14153,-2638,8),(14194,-2724,164),
          (14152,-2816,164),(14173,-3002,16),(14153,-3297,124),
          (14157,-4523,263),(14139,-5215,158),(14173,-5517,77))
    plant(m,g,"hazel",(14155,-3210,161),(14118,-3145,225),
          (14109,-3576,324),(14143,-3666,332),(14109,-4035,71),
          (14229,-4487,5),(14135,-4555,3),(14113,-5032,236))
    # Breaking the close shoulder by the retaining wall also explains
    # why the haul road turns away from the upper works.
    for profile,x,y,yaw,depth in (
            ("xlarge03",11380,-3051,65,36),("large01_veg",11482,-3106,18,19),
            ("large03",11552,-2997,321,33),("large02_veg",11609,-3082,151,21),
            ("large01",11660,-3048,82,24),("large03_veg",12485,-3088,173,34),
            ("xlarge02",12624,-2889,191,42),("large01",12727,-2874,64,18),
            ("large02_veg",12832,-2896,5,26)):
        stock(m,g,"cliffs/rocks_"+profile,x,y,yaw,depth,44,distance=3940)
    plant(m,g,"hazel",(11672,-2916,152),(11633,-2948,235),
          (11532,-3145,75),(11417,-2963,11),(12596,-3019,71),(12431,-3059,271))
    plant(m,g,"fern",(11621,-3026,31),(11708,-2852,72),
          (11626,-3019,241),(11761,-2662,167),(12042,-2725,29),
          (12141,-2720,150),(12107,-2801,65))
    plant(m,g,"sedge",(11787,-2764,75),(11895,-2756,128),
          (11765,-2787,42),(12164,-3031,14),(12012,-2922,271),
          (12353,-2840,104),(12325,-2742,57),(12367,-2755,4),
          (11695,-3102,279),(11738,-2990,53))
