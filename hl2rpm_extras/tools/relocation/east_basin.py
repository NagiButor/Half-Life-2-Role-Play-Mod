"""Distant ground visible beyond the tributary flats.

The survey origin and the tower stay in the western half of the view.
Keep the east end much lower than the wooded western ridge. This is
the view out across flat farmland, with the city behind the traveller.
"""
from math import cos, exp, radians, sin
from architecture import Surface
from terrain import Ground, ramp
from east_fields import DUST


def skyline(m, zero):
    # A skirt in the 1:16 sky room. It begins underneath the reverse
    # slopes of the actual playing surface. The centre stays completely
    # open around sky_camera. Do not place a double horizon on the sky.
    columns = (-2688,-2112,-1568,-1104,-768,-320,256,768,1120,1664,2176,2688)
    rows = (-2944,-2376,-1840,-1248,-768,-320,256,768,1232,1728,2216,2688)

    def level(x,y):
        def mound(a,b,w,d):
            return exp(-(((x-a)/w)**2+((y-b)/d)**2))
        city = ramp(-866,-1238,y)
        near = ramp(803,1196,max(abs(x),abs(y)))
        ripple = (.5*sin(x/104+y/57) + .6*sin(y/147-x/212) +
                  .25*cos(x/48-y/62) + .13*cos(x/27+y/41))
        z = 19 + ripple * 24 + (
            161 * mound(-1624,159,318,673) + 88 * mound(-1933,764,628,414)
            + 162 * mound(-1013,1473,592,360) + 131 * mound(-254,2036,638,590)
            + 51 * mound(975,1457,381,254) + 96 * mound(1639,1836,670,416)
            + 190 * mound(1882,840,365,659) + 84 * mound(1319,204,529,379)
            + 98 * mound(1772,-981,311,782))
        # Buda, beyond the river and the occupied industrial belt. Keep
        # the lower, near precinct beneath the tops of the housing rows.
        z = z * (1-city) + city * ramp(-1289,-2376,y) * (
            101 + 35*ripple + 174*mound(-1642,-2160,511,416)
            + 108*mound(-813,-2305,432,389) + 135*mound(674,-2472,928,551)
            + 132*mound(1446,-2268,367,450))
        return x,y,zero-92+(z+85)*near

    def patch(l,r,a,b):
        if -768 <= l and r <= 768 and -768 <= a and b <= 768:
            return None
        return (Surface(DUST+"_noprop",.47,.47),
                lambda x,y: .29+.17*sin(x/153+y/82)+.11*cos(x/108-y/136),48)

    shade = Ground(m, columns, rows, level, patch, base=zero-268, power=2)
    # EP2's low-poly stand-ins sit beyond the last playable row. Sink
    # the lower edge on both sides of each cluster into the slope.
    for x,y,angle,variant in (
            (-1227,-310,10,1),(-1355,-42,12,2),(-1421,263,1,1),
            (-1276,507,-33,1),(-1421,730,-36,2),(-1644,1128,-37,2),
            (-1222,1195,98,1),(-960,1246,110,1),(-683,1344,112,2),
            (-350,1717,82,1),(-55,1674,73,2),(199,1817,113,2),
            (845,1690,83,1),(1014,1512,28,1),(1168,1341,22,2),
            (1276,1077,29,2),(1345,736,11,1),(1428,462,-11,1),
            (1528,78,1,2),(1273,-234,15,1),(1593,-409,41,1),
            (1457,-779,53,2),(-1792,-1816,74,2),(-1368,-1788,91,1)):
        dx,dy = -sin(radians(angle)),cos(radians(angle))
        foot = min(shade.height(x+t*dx,y+t*dy) for t in (-145,-72,0,69,166))
        m.prop(f"props_foliage/tree_pine_card_cluster_0{variant}_skybox",
               (x,y,round(foot-10)),angle,solid=0,disableshadows=1,
               disableselfshadowing=1,ignorenormals=1)
    return shade
