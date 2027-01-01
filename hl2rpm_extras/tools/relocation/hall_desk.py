"""An old public writing desk reused by the housing office.

Two people can still fill out cards standing at opposite ends. The old tram
tickets have been replaced with forms. The loose duplicating sheet is still
in the south blotter and blank forms are stacked north of the divider.
"""
from math import cos, sin, pi, hypot, radians

from foundry import path as casting

DESK = "writing_desk"
HALF = 18.75
REACH = 50.
STAND = 38.6
RUN, RISE = 33., 8.8
SLOPE = hypot(RUN, RISE)
PAPER = "slips"


def surface(end, u, v, h=0):
    """On the writing slope, measured across, away from and above the wrist."""
    return (-end*u, end*(REACH-(RUN*v-RISE*h)/SLOPE),
            STAND+(RISE*v+RUN*h)/SLOPE)


def _shaft(m, y):
    from station_iron import X, Y, Z, IRON, clip_rect
    q = m.lod
    m.section("trestles")
    # A pair of splayed cast shoes supports the cross bearer and the
    # punched side plates. Keep all four feet flat on the tiled floor.
    m.beam((-15.7,y,2.72), (15.7,y,2.72), 3.6, 2.37, Y, IRON, .41)
    for sign in (-1, 1):
        x = 13.15*sign
        m.beam((x,y,0), (x,y,1.82), 6.4, 4.8, X, IRON, .88)
        m.beam((x,y,3.53), (.62*x,y,32.7), 2.6, 2.9, Y, IRON, .33)
        if q == 2:
            continue
        k = (8, 4)[q]
        arch = [(sign*(14.-8.*sin(a)), y, 32.77-9.3*(1.-cos(a)))
                for a in (i*pi/(k*2) for i in range(k+1))]
        m.sweep(arch, clip_rect(1.62,1.09), Y, IRON)
        for xx, z in ((x,5.4), (.653*x,30.2)):
            m.box((xx-sign*.41,y,z), (3.53,3.25,1.13), IRON, .38)
    m.beam((-17.4,y,33.61), (17.4,y,33.61), 3.5, 2.77, Y, IRON, .46)
    if q != 2:
        m.hoop((0,y,22), 6.21, 1.26, Y, IRON, (19,9)[q], depth=1.4)
        for sign in (-1, 1):
            m.round((sign*5.6,y,22),(sign*10.3,y,22),.83,Z,IRON,7)
        m.round((0,y,27.58),(0,y,32.43),.84,Y,IRON,7)
        m.round((0,y,11.72),(0,y,16.35),.83,Y,IRON,7)


def _pad(m, end):
    from station_iron import X, Z, Vector, IRON, WOOD, EDGE, clip_rect
    q = m.lod
    def at(x, v, h=0):
        return Vector(surface(end, x, v, h))
    # A separate blotter and carbon stack. Leave the back and edges
    # on the unprinted gutter of the atlas, clear of the two headers.
    skew = radians(-3.5 if end < 0 else 1.8)
    def paper(x, v, h):
        return at(x*cos(skew)-v*sin(skew)-2.22, v*cos(skew)+x*sin(skew)+15.91, h)
    if q < 2:
        m.beam(at(-16.7,16.11,.09),at(12.21,16.11,.09),29.21,.35,at(0,1)-at(0,0),EDGE,.14)
        m.beam(at(-17.1,1.18,.33),at(17.1,1.18,.33),1.26,.96,at(0,1)-at(0,0),WOOD,.27)
    z = .26 if q < 2 else -.03
    thick = .45 if end < 0 else 1.16
    outline = ((-11.85,-11.85),(11.85,-11.85),(11.85,11.85),(-11.85,11.85))
    start = len(m.charts)
    m.skin([[paper(x,v,h) for x,v in outline] for h in (z,z+thick)], PAPER)
    for j in range(start, len(m.charts)-1):
        m.charts[j] = (PAPER, [(u*.019+.001, v) for u,v in m.charts[j][1]])
    left = .004 if end < 0 else .504
    m.charts[-1] = (PAPER, [(left,.992),(left+.492,.992),(left+.492,.008),(left,.008)])
    if q == 2:
        return
    # The completion desk has lost one of its two pencils. A cord
    # through the ferrule tethers the remaining one to its eyelet.
    m.round(at(-5.87,29.,.42),at(1.18,29.,.42),.61,Z,IRON,7)
    for x in (-5.04,.3):
        m.beam(at(x,29.,.5),at(x,26.61,z+thick+.01),.77,.38,X,IRON)
    m.round(at(-5.81,26.65,z+thick+.15),at(1.24,26.65,z+thick+.15),.27,Z,IRON,7)
    if end > 0 or q == 1:
        return
    m.round(at(14.37,25.,0),at(14.37,25.,1.12),.7,X,IRON,10)
    m.round(at(13.82,4.29,.26),at(15.59,16.9,.26),.32,X,WOOD,6)
    m.round(at(15.53,16.38,.26),at(15.75,17.61,.26),.37,X,IRON,7)
    m.round(at(13.7,3.3,.23),at(13.89,4.48,.23),.17,X,IRON,5)
    m.sweep([at(15.75,17.54,.37),at(16.72,18.55,.95),at(16.93,20.14,.98),
             at(15.74,21.25,.42),at(14.56,22.9,.39),at(14.37,25.,.92)],
            clip_rect(.14,.14),Z,IRON)


def writing_desk(m):
    from station_iron import X, Y, Z, Vector, IRON, WOOD
    q = m.lod
    if q == 3:
        # A convex shell stops short of the visible lips. A use trace
        # from either aisle must reach the sheet, not the physics hull.
        m.section("clearance")
        m.skin([[Vector((x, y, z)) for y,z in (
            (-30,0), (30,0), (49,35), (49,38), (15.5,46.5),
            (-15.5,46.5), (-49,38), (-49,35))] for x in (-17.8,17.8)], IRON)
        return
    for y in (-30.,30.):
        _shaft(m, y)
    m.section("stretchers")
    m.round((0,-31.83,11.31), (0,31.83,11.31), 1.42, X, IRON, 9)
    for x in (-14.68,14.68):
        m.beam((x,-45.6,35.71), (x,45.6,35.71), 3.4, 2.52, X, WOOD, .39)
    for end in (-1, 1):
        m.section("blotter south" if end < 0 else "blotter north")
        m.beam(surface(end,0,0,-1.46), surface(end,0,SLOPE,-1.46),
               2*HALF, 2.92, X, WOOD, .56)
        for x in (-15.35,15.35):
            # The writing surface rests on fitted wedge-shaped cheeks.
            m.skin([[Vector((a, end*y, z)) for y,z in (
                (17.,36.46), (44.,36.46), (44.,37.62), (17.,44.84))]
                for a in (x-1.07,x+1.07)[::end]], WOOD)
        _pad(m,end)
    # The rack between the sloping ends has been pressed into service
    # as a form sorter. Keep it below a standing passenger's eye line
    # to the allocation board and clear of the backs of both benches.
    m.section("stationery rack")
    m.beam((0,-17.25,45.79), (0,17.25,45.79), 2*HALF-.4,3.22,X,WOOD,.51)
    for x in (-15.34,15.34):
        m.beam((x,-17.,40.52), (x,17.,40.52), 2.26,7.78,X,WOOD,.48)
    m.beam((-16.34,0,50.41),(16.34,0,50.41),1.83,7.,Y,WOOD,.42)
    if q == 2:
        return
    for x in (-15.36,15.36):
        # Half-round veneered ends echo the overlights above the clerks.
        n = (12,6)[q]
        cut = [(15.11,47.1)]
        cut.extend((15.11*cos(i*pi/n),51.2+7.*sin(i*pi/n)) for i in range(n+1))
        cut.append((-15.11,47.1))
        m.skin([[Vector((a,y,z)) for y,z in cut] for a in (x-1.4,x+1.4)], WOOD)
    for end in (-1,1):
        m.beam((-14.18,end*14.,49.16),(14.18,end*14.,49.16),1.73,3.91,Y,WOOD,.31)
        for x in (-6.85,6.85):
            m.beam((x,end*.81,50.55),(x,end*13.4,50.55),.85,6.68,X,WOOD,.25)
        if q == 0:
            for x in (-12.,0.,12.):
                m.round((x,end*14.55,49.48),(x,end*15.,49.48),.46,X,IRON,8)
    if q == 0:
        for x0,y0,h in ((0,3.71,6.21),(-10.39,-3.7,4.7),(10.39,3.34,5.53)):
            # Cream edges only. Folded cards stand on their short edge.
            i = len(m.charts)
            m.box((x0,y0,47.21+h/2), (5.4,4.1,h), PAPER, .19)
            for j in range(i,len(m.charts)):
                m.charts[j] = (PAPER, [(u*.039+.001,v) for u,v in m.charts[j][1]])
        m.section("rail")
        m.round((-15.4,0,55.85), (15.4,0,55.85), .91, Z, IRON, 12)
        for x in (-15.15,15.15):
            m.turn((0,0,55.85), [(x-1.73,1.46), (x+1.73,1.46)], IRON, 9, axes=(Y,Z,X))


def island(m, y, *, outside=False):
    """Share the sight line through the square doors, never duplicate the use targets."""
    x = -168
    m.prop(casting(DESK), (x,y,0), solid=0 if outside else 6)
    if outside:
        return
    # Only the two writing faces are interactive. Keep each trigger just
    # above the card and inside the apron, away from the aisle and seats.
    for end,key,title in ((1,"ws_routing","Housing instructions"),
                          (-1,"ws_blotter","Used carbon paper")):
        edges = []
        for v,h in ((2,0),(31,0),(31,2.3),(2,2.3)):
            _,b,c = surface(end,0,v,h)
            edges.append((round(y+b),round(c)))
        m.entity("func_button", (x, y+end*34,44), targetname=key, spawnflags=1025,
                 responsecontext="rpm_document:"+title, wait=.65, sounds=0,
                 children=[m.prism("yz",edges,x-16,x+16,"tools/toolsinvisible")])
