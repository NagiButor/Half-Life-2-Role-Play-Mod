"""Timber and terracotta for the two wings of the old crossing house.

Blender authoring only. Place in the local space of keeper_drawing, with
the reference face of a window in the plane y=0. The yard is towards +Y.
Glue surfaces lie inside the reveal to keep the brick and plaster distinct.
"""
from math import cos, sin, pi, sqrt
from mathutils import Vector

from keeper_drawing import EAST, WEST, FRONT, REAR, HALF_LEAF, HEAD, HOLE, rafters

X, Y, Z = Vector((1,0,0)), Vector((0,1,0)), Vector((0,0,1))
DARK, PAINT, IRON = "sleeper", "joinery", "oxidised"
ZINC, CLAY = "zinc", "earthenware"


def bent(r, n, *, inverted=False, gauge=.65):
    def arc(rad, i):
        a = pi*i/n
        return rad*cos(a), rad*sin(a)
    section = [arc(r,i) for i in range(n+1)]+[arc(r-gauge,i) for i in reversed(range(n+1))]
    return [(x,-y) for x,y in reversed(section)] if inverted else section


def keeper_eaves(m):
    # The load-bearing covering and its U/V seam are brushwork. The
    # missing front patch exposes the battens, tails and two purlins.
    fine = m.lod == 0
    m.section("tie beams")
    for y in (-130,-20,90):
        m.beam((7,y,150),(217,y,150),6,9, Y, DARK,.41)
        if not m.lod:
            m.box((112,y,192),(6,6,76),DARK)
            for sign in (-1,1):
                m.beam((112,y,174),(112+sign*58,y,194),5,5,Y,DARK)
    for x in (-191,-92):
        m.beam((x,-105,149),(x,67,149),6,9,X,DARK,.53)
        if m.lod < 2:
            m.box((x,-20,186),(5,6,66),DARK)
            for sign in (-1,1):
                m.beam((x,-20,176),(x,-20+sign*44,191),4,5,X,DARK,.35)

    m.section("purlins")
    for pitch in (FRONT,REAR):
        m.beam(pitch.point(-228,48,-22),pitch.point(3,48,-22),6,8,Y,DARK)
        if m.lod < 2:
            m.beam(pitch.point(96,0,-11),pitch.point(-20,116,-11),7,8,Z,DARK)
    m.beam((-240,-20,218),(99,-20,218),7,9,Y,DARK)
    m.beam((112,-184,229),(112,184,229),7,10,X,DARK)

    if m.lod < 2:
        m.section("jack rafters")
        for p,s,run in rafters():
            normal = X if p.wing else Y
            m.beam(p.point(s,.6,-10),p.point(s,run-.8,-10),4.6,6.6,normal,DARK)
        m.section("gap in sarking")
        left,right,a,b = HOLE
        for j,t in enumerate(range(a+6,b,11)):
            first,last = [(-193,-95),(-193,-132),(-193,-162),(-193,-95),
                          (-121,-95),(-193,-95)][j]
            m.beam(FRONT.point(first,t,-3.7),FRONT.point(last,t,-3.7),2.6,1.7,
                   Vector((0,.8,-.6)),DARK)
        if fine:
            m.beam(FRONT.point(-116,38,-3.7),FRONT.point(-145,86,-2),2.8,1.4,X,DARK)
            for t,u,width in ((27,-189,56),(28,-116,20),(85,-175,43),(39,-191,12)):
                # Torn edges expose a few short ends of individual tiles.
                m.beam(FRONT.point(u,t,-.8),FRONT.point(u+width,t,-.8),8,1.7,
                       Vector((0,.8,-.6)),CLAY)

    m.section("barge boards")
    for p in (EAST,WEST,FRONT,REAR):
        run = 116 if p.wing else 132
        for s in ((-243,) if p.wing else (-187,187)):
            normal = X if p.wing else Y
            m.beam(p.point(s,0,-9.8),p.point(s,run,-9.8),3.7,10,normal,PAINT,.4)
            if not m.lod:
                side = s+(-2.2 if s<0 else 2.2)
                m.beam(p.point(side,0,-5.3),p.point(side,run,-5.3),1.8,3.1,normal,DARK)
    for p,a,b,r in ((EAST,-188,188,132),(WEST,-188,-136,132),(WEST,96,188,132),
                    (FRONT,-244,-20,116),(REAR,-244,-20,116)):
        m.beam(p.point(a,r-1,-8),p.point(b,r-1,-8),3.1,8.9,Y if p.wing else X,PAINT)

    m.section("ridge rolls")
    for p,a,b,ref in ((EAST,-189,189,-X),(FRONT,-245,99,Y)):
        m.sweep((p.point(a,0,-1.9),p.point(b,0,-1.9)),
                bent(5,(10,7,4)[m.lod],gauge=1.7),ref,CLAY)
        if fine:
            for s in range(a+12,b-1,18):
                m.sweep((p.point(s,0,-1.9),p.point(s+1.8,0,-1.9)),bent(5.6,7,gauge=.8),ref,CLAY)
    if m.lod == 2:
        return
    m.section("rolled gutters")
    for p,a,b,r in ((EAST,-188,188,135),(WEST,97,188,135),
                    (FRONT,-244,-19,119),(REAR,-244,-19,119)):
        ref = Y if p.wing else -X
        m.sweep([p.point(a,r,-.5),p.point(b,r,-.5)],bent(3.65,6,inverted=True),ref,ZINC)
        if fine:
            for s in range(a+9,b-1,40):
                m.sweep([p.point(s,r,-.5),p.point(s+1.4,r,-.5)],
                        bent(4,5,inverted=True,gauge=.86),ref,IRON)
    for p,s,r in ((EAST,141,135),(REAR,-201,119),(FRONT,-218,119)):
        ref = X if p.wing else Y
        outlet = (s,-122 if p==REAR else 82,11) if p.wing else (230,s,11)
        u,v,_ = outlet
        path = [(u+(0 if p.wing else 8),v+(8*p.side if p.wing else 0),9),
                (u,v,14),(u,v,32),(u,v,116),p.point(s,r,-13),p.point(s,r,-4)]
        ring = [(2.56*cos(j*pi/5),2.56*sin(j*pi/5)) for j in range(10)]
        m.sweep(path,ring,ref,ZINC)
        if fine:
            for z in (24,73,110):
                m.turn((u,v,z),[(-1.6,2.7),(-1.2,3.12),(1.3,3.12),(1.9,2.6)],IRON,10)
                m.box((u if p.wing else u-4,v-4*p.side if p.wing else v,z),
                      (1.6,5,1.8) if p.wing else (5,1.6,1.8),IRON)


def keeper_eye(m):
    # A brick surround with a louvered cast grille recessed into it.
    # An annulus is essential. A cone cap hides the grille side-on.
    n = (24,14,8)[m.lod]
    m.section("oculus")
    def loop(r,d):
        return [Vector((r*cos(i*2*pi/n),d,-r*sin(i*2*pi/n))) for i in range(n)]
    m.skin([loop(14,-.65),loop(14,1),loop(12,2),loop(11.6,3.7),
            loop(9,3.7),loop(8.5,3),loop(8.5,-.65)],"earthenware",closed=True)
    m.turn((0,0,0),[(-1.2,8.6),(.51,8.6)],IRON,n,axes=(X,-Z,Y))
    if m.lod < 2:
        for z in range(-6,7,3):
            w = sqrt(8.5**2-z*z)
            m.beam((-w,1.7,z),(w,1.7,z),2.68,.87,Vector((0,.8,-.6)),PAINT)
        if not m.lod:
            for j in range(0,n,2):
                a = j*2*pi/n
                m.beam((9.2*cos(a),3.77,9.2*sin(a)), (11.65*cos(a),3.77,11.65*sin(a)),
                       .26,.48,Y,"cutstone")


def surround(m, kind):
    # 64 x 76 rough opening, set 12 deep in the existing wall.
    # The abandoned rear sash is absent right down to the pivot pins.
    # Leave a clear 56 x 66 route through it.
    passage = kind == "door"
    rear = kind == "escape"
    top, base = (HEAD,0) if passage else (76,6)
    fine = not m.lod
    m.section("frame and sill")
    if not passage:
        profile = [(-14,.35), (4,.35), (5.4,1.6), (5.4,4.6), (.2,6), (-14,6)]
        m.sweep(((-36,0,0),(36,0,0)),profile,Y,"cutstone")
    m.box((0,-5.4,top-2.1),(56,6.2,4.2),PAINT,.33)
    for sign in (-1,1):
        m.box((sign*30,-5.4,(base+top)/2),(4,6.2,top-base),PAINT,.33)
        if m.lod < 2:
            for y in (-1.9,-8.9):
                m.box((sign*29.8,y,(base+top-3)/2),(5.1,1,top-base-3),DARK)
                m.box((sign*15.5,y,top-1.7),(31,1,3.5),DARK)
        if passage:
            # The next four units reduce the 56 wide timber opening to
            # the leaf. Keep the stops on the inside of the hinge line.
            depth = 28-HALF_LEAF
            m.box((sign*(28-depth/2),-6,54.9),(depth,8,109.8),PAINT,.29)
            if m.lod < 2:
                m.box((sign*(HALF_LEAF+.26),-10.4,54.9),(2.9,2.4,109.8),DARK,.24)
        if fine and rear:
            for z in (base+9,top-14):
                m.turn((sign*27.8,-7.8,z),[(-2,.7),(-1,.86),(2,.86),(2.3,.65)],IRON,8)

    if kind == "case":
        m.section("three lights")
        m.box((0,-5.4,53),(56,4,3.8),PAINT,.19)
        m.box((0,-5.4,28.55),(3.2,4,45.1),PAINT,.23)
        if m.lod < 2:
            m.box((0,-5.4,63.35),(1.5,2.4,16.9),PAINT)
            for sign in (-1,1):
                for z in (8,29,49):
                    m.box((sign*14.8,-5.4,z),(26.4,2.4,1.6),PAINT)
                if fine:
                    for x in (3.1,26.7):
                        m.box((sign*x,-5.4,28.5),(1.4,3.1,42),PAINT)
                    m.box((sign*1.24,-7.6,30),(2.1,1,5.2),IRON,.14)
            if fine:
                m.beam((0,-8,30),(0,-10,30),.82,.82,X,IRON)
                m.beam((0,-10,30),(0,-10,26),1,.82,X,IRON)

    m.section("lintel and arch")
    # A very shallow segmental head carried over the square timber frame.
    # Set each taper in the brick course behind it on the near LOD.
    m.box((0,.01,top+2.2),(78,3.6,5.2),"keeper_brick")
    def stone(x,k):
        return x*(1+.05*k),top+3+7*k+3.8*(1-(x/39)**2)
    n = (13,5,1)[m.lod]
    for j in range(n):
        left,right = -39+78*j/n,-39+78*(j+1)/n
        d = 2.6 if j != n//2 else 3.3
        if fine:
            left += .16
            right -= .16
        def ring(y):
            return [Vector((u,y,z)) for u,z in
                    (stone(left,0),stone(left,1),stone(right,1),stone(right,0))]
        m.skin([ring(-.68),ring(d)],"earthenware" if fine else "keeper_brick")
    if m.lod == 2:
        return
    for sign in (-1,1):
        m.box((sign*35,.4,(base+top)/2),(6,2.9,top-base),"keeper_brick")
        if fine:
            for z in range(base+6,top,12):
                m.box((sign*39,.03,z),(3.2,2.8,5.76),"keeper_brick")


def keeper_case(m):
    surround(m,"case")


def keeper_escape(m):
    surround(m,"escape")


def keeper_door(m):
    surround(m,"door")


def circular(r,n):
    return [(r*cos(2*pi*j/n),r*sin(2*pi*j/n)) for j in range(n)]


def keeper_elbow(m):
    # The flue of props_forest/furnace01 is eccentric. The new collar
    # starts on its actual top ring. The bend stops inside the brickwork.
    n, turns = ((14,7),(9,4),(6,2))[m.lod]
    m.section("smoke elbow")
    route = [(0,0,-2.6)]
    for j in range(turns+1):
        a = pi*.5*j/turns
        route.append((0,10.4*(cos(a)-1),10.4*sin(a)))
    route.append((0,-23.6,10.4))
    m.sweep(route,circular(4.31,n),X,IRON)
    if m.lod < 2:
        m.turn((0,-22.3,10.4),[(-1.8,7.4),(.1,7.4),(1.3,6),(1.5,4.7)],IRON,
               n,axes=(X,-Z,Y))
        m.turn((0,0,0),[(-2.9,4.6),(-2.7,5),(.6,5),(.96,4.42)],"enamel",n)
    if not m.lod:
        for j in (1,3,5):
            a = pi*.5*j/turns
            center = (0,10.4*(cos(a)-1),10.4*sin(a))
            m.turn(center,[(-.42,4.28),(-.23,4.66),(.31,4.66),(.44,4.28)],IRON,
                   n,axes=(X,Y*cos(a)+Z*sin(a),Z*cos(a)-Y*sin(a)))


def keeper_valve(m):
    # Feed and return meet the two factory unions. The thermostat
    # clears the east door as it swings inward against the wall.
    m.section("water return")
    n = (10,7,4)[m.lod]
    for y,z,d in ((24,13.77,1),(-24,-15.65,-1)):
        x = -1.6 if d>0 else 1.5
        end = y+d*9
        path = [(x,y-d,z),(x,end-d*3,z),(x,end-d*.6,z-.8),
                (x,end,z-3),(x,end,-19.1)]
        m.sweep(path,circular(1.1,n),X,PAINT)
        if m.lod<2:
            m.turn((x,end,-18.1),[(-.35,2.8),(.8,2.8),(1,1.1)],IRON,n)
            m.turn((x,y+2*d,z),[(-1,1.2),(-.88,1.66),(1,1.66),(1.2,1.1)],
                   IRON,6,axes=(X,-Z,Y))
    if not m.lod:
        m.turn((-1.6,30,13.77),[(-1.7,1.75),(1.1,1.75),(1.46,1.1),(4.5,.61)],IRON,8)
        m.turn((-1.6,30,18),[(-.5,2.3),(.46,2.3)],"enamel",10)


def keeper_exchange(m):
    # Local datum (-149,-102,96) behind the meter. Two conduits
    # climb the service wall and make a clipped bend towards the gable.
    n = (9,6,4)[m.lod]
    m.section("switchboard")
    m.box((6,-.9,0),(84,2.35,64),"walnut",.33)
    for j in range(2):
        x,z = 7.5*j-4,47+4*j
        if m.lod<2:
            pts = [(x,4,23),(x,4,z-6),(x-.75,4,z-2.4),(x-3,4,z-.5),
                   (x-6,4,z),(-54,4,z),(-58,4,z),(-63,4,z)]
        else:
            pts = [(x,4,23),(x,4,z-3),(x-4,4,z),(-63,4,z)]
        m.sweep(pts,circular(1.21,n),Y,"enamel")
        if not m.lod:
            for u in (-49,-16):
                m.turn((u,4,z),[(-.82,1.19),(-.71,1.68),(.71,1.68),(.82,1.19)],
                       IRON,n,axes=(Y,Z,X))
                m.box((u,1.13,z),(1.5,6.48,2.18),IRON)
            m.turn((x,4,27),[(-.88,1.45),(-.66,1.8),(.77,1.8),(.91,1.39)],ZINC,n)
    if m.lod==2:
        return
    m.section("signal cutouts")
    m.box((30,1,18.1),(25,2,14),IRON,.51)
    for j,x in enumerate((22.7,30,37.3)):
        profile = [(.9,2.58),(2.7,2.58),(3.3,2.17),(4.2,2.17)]
        if not m.lod and j!=1:
            profile.extend([(4.25,2.51),(5.5,2.51),(5.81,2.14),(6.4,1.37)])
        m.turn((x,1.1,18),profile,PAINT if j!=1 else "enamel",n,axes=(X,-Z,Y))
        if j!=1:
            m.turn((x,1.1,18),[(4,1.27),(6.55,1.27)],IRON,n,axes=(X,-Z,Y))
    # Dressed lead from the receiver, a jumper between the boxes and
    # a loop down to the terminal strip. Plugs meet the backs of the sets.
    cords = [[(4,12,-24),(4,12,-27),(5,10,-32),(6,9,-35),(5,13,-36)],
             [(29,5,-15),(31,6,-23),(27,7,-29),(26,9,-34),(26,15,-36)],
             [(14,6,3),(17,6,2),(20,6,-.8),(19,6,-5),(24,6,-6)],
             [(30,5,11),(30,5,6),(31,5,4)]]
    for cord in cords:
        m.sweep(cord,circular(.64,n),Vector((.46,.85,.31)).normalized(),IRON)
    if not m.lod:
        for x in (-32,44):
            for z in (-27,27):
                m.turn((x,0,z),[(0,1.04),(.48,.99),(.75,.65)],IRON,6,axes=(X,-Z,Y))
        # Painted line tags under the three porcelain fuse carriers.
        for x in (22.7,30,37.3):
            m.box((x,2.19,12.7),(5.6,.45,1.7),"newsprint")


def keeper_leads(m):
    # A buried service rises beside the radiator fins on the east
    # side of the transformer. The tank lid is the local Z datum.
    m.section("feeder box")
    m.box((65,6,-35),(17,37,38),"enamel",1.35)
    m.box((64,6,-15.6),(20,39,2.1),IRON,.72)
    n = (10,7,5)[m.lod]
    for i in (-1,0,1):
        x = i*24
        y = i*11+6
        m.round((64,y,-93),(64,y,-53),2.25,Y,IRON,n)
        socket = [(-1,3.6),(1.46,3.6),(1.54,2.2),(14,1.56)]
        if m.lod < 2:
            socket = socket[:3]
            for k in (1.98,5.53,9.08):
                socket.extend([(k,2.13),(k+.37,3.98),(k+1.12,3.98),(k+2.5,2.1)])
            socket.extend([(12.6,2.05),(14,1.49)])
        m.turn((x,0,0),socket,"walnut",n)
        high = 27-i*7
        path = [(x,0,12),(x,0,high-6),(x+3,0,high),(x+13,1,high+1),
                (53,y,high-6),(62,y,high-10),(65,y,high-20),(65,y,-16)]
        if m.lod == 2:
            path = [path[k] for k in (0,2,5,7)]
        m.sweep(path,circular(1.04,n),Y,IRON)
        if not m.lod:
            m.turn((x,0,13.7),[(-.5,1.84),(1.05,1.84)],ZINC,8)
            m.turn((65,y,-14.55),[(-.5,2.46),(.86,2.46),(2.3,1.41)],IRON,n)
    if m.lod<2:
        for z in (-46,-24):
            m.box((52,6,z),(12,28,3),IRON,.36)
        m.box((73.8,5,-33),(2,33,32),IRON,.65)
        m.box((75,14,-33),(2,3,5),ZINC,.51)
