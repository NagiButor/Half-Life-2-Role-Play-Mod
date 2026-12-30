"""The windbreaks and former grazing lands of the eastern approach.

Landscape references include the Szilas floodplain, Naplas and Cinkota. Keep a clear
skyline between the pines, the low wet meadows and the long farm frontage.
Only the managed stands use a planting schedule. Specimen trees, stumps,
the missing highway rows and the view from the rail cut are set individually.
"""
from math import cos, sin, hypot
from east_fields import (DITCH, LANE, MILL, POWER, ROAD, SITES,
                         distance, spot)
from terrain import curve
from wayside import plant, stock

FOLIAGE = "props_foliage/"


def high_woods(m,g):
    # Each course follows the actual plantation boundary. x1 y1 x2 y2,
    # width across contour, minimum spacing, species. Leave the convex
    # edge of the hill open above the railway, not a curtain at the arch.
    stands = (
        (-12995,2690,-10976,2970,1350,305,"ridge"),
        (-11274,3288,-9234,2725,1261,306,"ridge"),
        (-9083,2247,-7913,-584,1330,346,"ridge"),
        (-13276,8040,-9936,7777,1330,304,"ridge"),
        (-10850,6731,-8974,7230,990,259,"ridge"),
        (-9521,8344,-7165,9518,1803,288,"ridge"),
        (-8511,7958,-6101,8430,1010,340,"ridge"),
        (-9522,-6976,-11062,-9381,1472,320,"ridge"),
        (-8848,-7413,-7588,-6342,1105,338,"coppice"),
        (-6766,-6340,-6108,-4153,721,277,"coppice"),
        (-2145,-5579,-2464,-3646,609,327,"coppice"),
        (-2860,5562,-2031,7892,1290,313,"coppice"),
        (2821,7553,3470,10261,1450,341,"ridge"),
        (3727,9704,6768,10146,1976,335,"ridge"),
        (5231,8393,8141,9006,1508,305,"ridge"),
        (8706,8843,11204,7738,1608,309,"ridge"),
        (10244,7213,11211,5045,1286,303,"ridge"),
        (11303,4084,10703,914,1176,363,"coppice"),
        (10110,-1219,9123,-1807,891,283,"coppice"),
        (8007,-4947,9236,-7461,1704,307,"ridge"),
        (7038,-7443,5114,-7020,1270,284,"ridge"),
        (5372,-6331,4429,-4984,1244,335,"coppice"),
    )
    zones = {"ridge": ("fir","cedar","spruce","fir","cedar","tower","spruce","cedar"),
             "coppice": ("lime","lime","pear","old","dry","lime","pear","old")}
    # A warped staggered planting row keeps the trees clear of adjacent
    # trunks as well as walkable slopes, the cable right of way and tracks.
    def reserved(x,y):
        if abs(x-curve(y,ROAD)) < 850:
            return True
        if x < 0 and distance(x,y,LANE) < 460:
            return True
        if x > -320 and distance(x,y,MILL) < 394:
            return True
        if -10340 < y < 5720 and distance(y,x,DITCH) < 265:
            return True
        if any(spot(x,y,a,b,w,h)<308 for a,b,_,w,h in SITES.values()):
            return True
        if x < POWER[0][0]-420 or x > POWER[-1][0]+420:
            return False
        return abs(y-POWER[0][1]-(x-POWER[0][0])*1674/1996) < 726

    occupied = []
    for a,b,end,top,width,spacing,kind in stands:
        length = hypot(end-a,top-b)
        ux,uy = (end-a)/length,(top-b)/length
        # Vary the side of the path with the older and taller growth.
        # This also leaves natural light over the stock-drives between lots.
        for row in range(1+int(width/spacing)):
            for tree in range(1+int(length/spacing)):
                hd = a*.036+b*.043+row*11.3+tree*1.473
                age = cos(hd+row+sin(tree*6.2))
                ext = tree*spacing+spacing*(.45*(row%2)+.19*cos(hd*3))
                lat = row*spacing-width*.5+spacing*(.23*sin(1.73*hd)+.23*cos(.8*tree))
                x,y = round(a+ext*ux-lat*uy),round(b+ext*uy+lat*ux)
                if (x < -13506 or x > 14131 or abs(y)>13562 or reserved(x,y)
                        or age < -.96 or any((x-u)**2+(y-v)**2<164**2 for u,v in occupied)):
                    continue
                species = zones[kind]
                index = (int(hd*173)+tree)%len(species)
                key = species[index]
                if abs(lat) > width*.36 and age < -.48:
                    key = "sapling" if kind=="ridge" else "pear"
                heading = int((hd*517+row*211)%360)
                plant(m,g,key,(x,y,heading))
                occupied.append((x,y))


def windbreak(m,g):
    # A few surviving poplars still mark the old unbroken route. South of
    # the tollhouse several bases were sawn off to clear the checkpoint.
    for sign, course in (
            (-1,(-10826,-10488,-10159,-9763,-9438,-8774,-8418,-8019,
                 -6802,-6457,-5733,-5418,-5018,-4626,-3529,-3147,-2760,
                 -2390,-1350,-990,-589,-254,146,484,890,1218,1946,2692,
                 3078,4874,5291,5643,6050,6409,6777,7174,8385,8758,9178,9630)),
            (1,(-10957,-10591,-9903,-9206,-8489,-8109,-7666,-7305,
                -7023,-6609,-6284,-4814,-4476,-4165,-3235,-1986,-1692,
                -1276,-941,-531,306,733,1118,1548,3146,3564,3920,4325,
                4702,5028,6312,7080,7466,7930,8698,9019,9424,9777))):
        for y in course:
            x = round(curve(y,ROAD)+sign*(492+31*sin(y/814)))
            # Do not plant under the wire swinging from the last mast.
            if y > 8150 and abs(y-POWER[0][1]-(x-POWER[0][0])*1674/1996)<556:
                continue
            plant(m,g,"pop",(x,y,int(y*1.731)%360))
    for x,y,yaw in ((62,-11309,151),(-5,-11678,10),(1014,-11348,44),
                    (1036,-11611,312),(997,-11903,79),(42,-10836,304)):
        stock(m,g,FOLIAGE+"tree_stump01",x,y,yaw,7,23,distance=2560)

    # The oak over the lane and its two sisters at the pasture boundary
    # are visible at a distance. Do not place one under the power lines.
    for x,y,yaw in ((-7907,4336,273),(-3309,5514,71),(2766,5470,191),
                    (5504,5773,72),(6203,6499,28),(8537,559,313),(4410,-796,280)):
        stock(m,g,FOLIAGE+"oak_tree01",x,y,yaw,10,54,distance=10312)
    plant(m,g,"lime",(-12426,3863,307),(-11478,3708,235),(-10762,3315,76),
          (-9773,3050,113),(-8846,3949,286),(-8441,3986,66),(-7672,4505,38),
          (-7675,4669,61),(-7021,4098,319),(-6589,3932,41),(-6483,3627,105),
          (-7016,6728,307),(-6912,7328,70),(-6428,6684,176),(-5301,5917,106),
          (-4707,3869,68),(-4101,5100,170),(-2924,5209,14),(-2444,5113,271),
          (-985,5250,70),(-1245,5164,53),(-1278,3430,192),(-937,3195,207))
    plant(m,g,"pear",(-7714,4831,211),(-7219,4805,45),(-6439,6385,42),
          (-5721,5896,215),(-5487,5739,78),(-5243,5572,245),(-5230,5487,257),
          (-5032,3836,56),(-4788,3943,283),(-4407,4027,314),(-3743,5134,176),
          (-3193,5146,269),(-2240,5223,26),(-2028,5245,253),(-1091,4847,236))
    # The watercourse retains trees only on its outside bends. Keep
    # breaks that can be followed between the land drain and the fields.
    for y,bank in ((-8826,1),(-8604,1),(-7896,-1),(-7071,-1),(-6430,1),
                   (-5643,1),(-5460,1),(-4370,1),(-4031,1),(-3801,-1),
                   (-3125,-1),(-2810,-1),(-2674,-1),(-1796,1),(-1241,1),
                   (-851,1),(311,1),(578,-1),(1412,-1),(1778,-1),(2308,1),
                   (2558,1),(3145,-1),(3610,-1)):
        x = round(curve(y,DITCH)+bank*(308+53*cos(y/663)))
        plant(m,g,"old" if y%3==1 else "lime",(x,y,y%360))
        plant(m,g,"hazel",(x-46*bank,y-81,y%259))
        plant(m,g,"sedge",(x-80*bank,y+59,y%303))
    # The old pear lines mark both sides of the hayfield access.
    for y, xs in ((3875,(3227,3656,4074,4964,5382,5793,7044,7472,7900,8325)),
                  (4257,(3244,3663,4480,4931,5423,7419,7869,8337)),
                  (4675,(3646,4059,4490,4940,5356,7480,7903))):
        for x in xs:
            plant(m,g,"pear",(x,y+(x%59),x%360))
