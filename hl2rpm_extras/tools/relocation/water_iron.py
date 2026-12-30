"""Canal Nine. Cast street fittings in Source units.

The pressed lever is a separate rigid body. The stop, spindle and
collar belong to the column. Their bearing centres must agree with
the button in nine.py. The drain is set under the lip, not the shaft.
"""
from math import cos, sin, pi

from mathutils import Vector

X, Y, Z = Vector((1,0,0)), Vector((0,1,0)), Vector((0,0,1))
BLUE, IRON, EDGE, PIPE = "well_blue", "oxidised", "enamel", "zinc"


def oval(width, height, n):
    return [(width*cos(i*2*pi/n),height*sin(i*2*pi/n)) for i in range(n)]


def apron(m):
    # A single dressed slab. Four short radiused ends protect the
    # corners where the handcarts pass on the way to the landing.
    def course(w,d,h,r):
        def bend(i):
            a, b = ((1,1),(-1,1),(-1,-1),(1,-1))[i]
            s = (5,2,1)[m.lod]
            for j in range(s+1):
                t = (i+j/s)*pi/2
                yield Vector(((w-r)*a+r*cos(t),-6+(d-r)*b+r*sin(t),h))
        return [p for i in range(4) for p in bend(i)]
    m.section("bluestone bed")
    profiles = [(48,28,-.8,11),(48,28,1.67,11),(47.42,27.42,2.25,10.42)]
    m.skin([course(*p) for p in profiles if not m.lod or p[2]!=1.67],"socle")
    m.section("drain below nozzle")
    m.turn((0,-14,0),[(2.14,9.6),(2.57,9.6)],IRON,(28,16,10)[m.lod])
    if m.lod < 2:
        # Open centre in the galvanised lip, with the darker cast-iron
        # floor visible through the grating. A capped turn here would
        # cover the whole opening with a solid reflective plug.
        rim = ((2.52,8.96),(2.83,8.82),(2.86,8.64),(2.69,8.15),(2.52,8.09))
        m.skin([[Vector((x,y-14,z)) for x,y in oval(r,r,(28,16)[m.lod])]
                for z,r in rim],PIPE,closed=True)
        m.turn((0,-14,0),[(2.54,8.12),(2.62,8.12)],"armour",(28,16)[m.lod])
        for j in range(-4,5):
            u = j*1.7
            half = (8.22**2-u*u)**.5
            m.box((u,-14,2.76),(.81,2*half,.45),EDGE,.09)
        if not m.lod:
            for j in (-1,1):
                m.box((0,-14+2.42*j,2.65),(15.72,.56,.25),EDGE)


def water_pillar(m):
    """Street supply on the residential main, facing down local Y."""
    if m.lod == 3:
        # The two-inch setting and grating don't need a step up. Keep
        # the use trace clear of the handle, directly above the outlet.
        m.turn((0,0,0),((0,5.03),(44,3.54)),IRON,8)
        return
    k = m.lod
    n = (24,14,9)[k]
    apron(m)
    m.section("flared foot and barrel")
    profile = ([(2.04,6.81),(2.6,7.12),(3.55,7.12),(3.93,6.55),
                (4.01,5.51),(5.17,5.11),(5.76,4.91),(6.2,4.87),
                (7.17,4.87),(8.25,4.61),(19.3,3.36),(27.55,3.11),
                (29.7,3.31),(30.54,3.68),(31.12,4.05),(32.24,4.05),(32.65,3.85)],
               [(2,6.93),(3.9,6.93),(4.41,5.47),(7.2,4.86),(21.8,3.26),
                (29.74,3.24),(31.17,4.05),(32.65,4.05)],
               [(2,6.65),(4,6.65),(5.24,4.94),(26,3.19),(32.61,3.99)])[k]
    m.turn((0,0,0),profile,BLUE,n,pi/2)
    if k == 0:
        for i in range(4):
            a = i*pi/2+pi/4
            x, y = 5.98*cos(a),5.98*sin(a)
            m.turn((x,y,3.81),[(0,.59),(.51,.59),(.68,.48)],IRON,6,a)
        for i in range(8):
            a = i*pi/4
            axis = Vector((cos(a),sin(a),0))
            m.round(axis*4.77+Z*6.92,axis*3.34+Z*19.27,.217,Z.cross(axis),BLUE,7)
        # Flange bolts and a thin gasket separating the castings.
        m.turn((0,0,0),[(32.5,4.14),(32.91,4.14)],IRON,24)
    m.section("bonnet and keyed cap")
    bonnet = ([(32.74,4.44),(33.16,4.7),(33.84,4.7),(34.23,4.22),
               (38.74,4.19),(40.57,4.46),(41.48,4.46),(41.76,4.15),
               (42.16,4.19),(43.03,3.7),(44.55,2.19),(44.97,1.27)],
              [(32.59,4.59),(34.05,4.59),(34.38,4.18),(41.63,4.32),(44.89,1.37)],
              [(32.55,4.32),(41.6,4.32),(44.82,1.4)])[k]
    m.turn((0,0,0),bonnet,BLUE,n,pi/2,axes=(X*.895,Y,Z))
    if k<2:
        m.turn((0,0,44.74),[(0,.9),(.71,.9)],IRON,6)
        m.turn((0,0,0),[(41.41,4.55),(41.9,4.55)],EDGE,n,axes=(X*.896,Y,Z))
    m.section("swan neck and ferrule")
    if not k:
        m.turn((0,0,36.4),[(3.5,2.49),(4.63,2.49),(5.18,2.1),(5.72,1.64)],
               BLUE,16,axes=(X,Z,-Y))
    bend = [(0,-3.53,36.4),(0,-10.55,36.4)]
    s = (6,3,2)[k]
    bend += [(0,-10.55-3.45*sin(i*pi/2/s),32.95+3.45*cos(i*pi/2/s))
             for i in range(1,s+1)]
    bend.append((0,-14,31.13))
    m.sweep(bend,oval(1.35,1.35,(14,10,6)[k]),X,BLUE)
    m.turn((0,-14,0),[(30.35,1.63),(31.63,1.63)] if k else
           [(30.31,1.48),(30.5,1.63),(31.48,1.63),(31.9,1.41)],PIPE,(16,10,6)[k])
    if not k:
        m.turn((0,-14,0),[(30.212,1.04),(30.36,1.04)],IRON,16)
    # The lever rotates on this stud about the X axis.
    m.turn((0,0,38.4), [(3.08,1.46),(5.12,1.46),(5.35,1.18),(7.44,1.18)],
           IRON,(14,8,6)[k],axes=(Y,Z,X))
    if not k:
        m.turn((0,0,38.4),[(7.25,1.3),(7.97,1.3)],PIPE,6,axes=(Y,Z,X))


def water_handle(m):
    # Local origin at the centre of the outboard boss, x=6.14.
    k = m.lod
    m.section("rocker")
    m.turn((0,0,0), [(-.96,1.76),(.96,1.76)],BLUE,(16,10,6)[k],axes=(Y,Z,X))
    link = [(0,.05,0),(0,-3,-.12),(1.8,-6.9,-1.4),(1.97,-13,-1.74)]
    m.sweep(link[::3] if k==2 else link,oval(.65,.97,(9,6,4)[k]),X,BLUE)
    m.section("worn grip")
    rings = [(-.1,1.33),(.52,1.54),(1.84,1.48),(2.77,1.24),(9.36,1.34),
             (10.12,1.52),(10.8,1.46),(11.25,1.07)] if not k else [(0,1.49),(11.17,1.33)]
    m.turn((0,-13,-1.74),rings,EDGE,(16,9,6)[k],axes=(Y,Z,X))
    if not k:
        for x in (.98,9.82):
            m.turn((x,-13,-1.74),[(-.28,1.54),(.28,1.54)],PIPE,12,axes=(Y,Z,X))


def water_crook(m):
    """Overreach light fixed on the masonry terminal of the footbridge.

    The old conduit passes through the stem, around the swept head and
    into the bell. The folded stay lands on the lower clamp. Model X
    is inward, so the same iron is used on diagonally opposite corners.
    """
    k = m.lod
    n = (20,12,7)[k]
    m.section("bolted upstand")
    foot = [[(-.6,8.53),(1.72,8.53),(2.48,7.85),(2.98,6.03),
             (4.62,5.85),(6.16,5.17),(29,4.83),(33,4.45),(37.7,2.93),(39.41,2.84)],
            [(-.6,8.42),(2.48,8.13),(4.71,5.66),(32.5,4.66),(39,2.84)],
            [(-.6,7.13),(32.5,4.89),(39,2.84)]][k]
    m.turn((0,0,0),foot,IRON,n)
    if k == 0:
        for i in range(4):
            t = (i+.5)*pi/2
            x,y = 6.93*cos(t),6.93*sin(t)
            m.turn((x,y,2.28),[(0,.96),(1.1,.96),(1.27,.77)],PIPE,6)
    m.section("standard")
    members = [(38,2.57),(43.86,2.57),(112,1.96),(137,1.96)]
    m.turn((0,0,0),members if k!=2 else [members[0],members[-1]],EDGE,n)
    if k != 2:
        for h,r in ((7.66,5.46),(29.24,5.02),(41.3,3.51),(102.77,3.14),(133,2.64)):
            m.turn((0,0,h), [(0,r-.61),(.73,r),(2.68,r),(3.21,r-.48)] if not k else
                   [(0,r),(3.21,r)],IRON,n)
    m.section("swept head")
    # Two tangent-radius bends, joined in the straight reach.
    steps = (12,7,4)[k]
    top = [(27-27*cos(t),0,136.71+27*sin(t))
           for t in (pi*.5*i/steps for i in range(steps+1))]
    top.extend((87+12*sin(t),0,151.71+12*cos(t))
               for t in (pi*.5*i/steps for i in range(steps+1)))
    top.append((99,0,148.6))
    m.sweep(top,oval(1.63,1.63,(12,8,5)[k]),Y,EDGE)
    m.turn((99,0,0),[(147.53,3.68),(149.86,3.68),(151.52,2.13)],IRON,n)
    m.section("brace")
    support = [(0,0,104),(11,0,105.6),(20,0,108.1),(29,0,113),
               (38,0,120),(56,0,141),(70,0,154),(76,0,157.4),(85,0,159.5),(97.5,0,158.16)]
    if k == 2:
        support = [support[j] for j in (0,3,6,-1)]
    m.sweep(support,[(-1.18,-.8),(1.18,-.8),(1.18,.8),(-1.18,.8)],Y,IRON)
    if k<2:
        m.round((38,0,120),(38,0,164),.86,Y,IRON)
        # Tension ring tucked into the corner, visually distinct from
        # the straight runs and lattice of the main bridge below it.
        m.hoop((19.89,0,133.49),16.75,1.23,Y,EDGE,(34,17)[k],depth=1.72)
        if not k:
            for u,h in ((2.91,133.55),(36.95,133.53)):
                m.round((u,-1.9,h),(u,1.9,h),1.94,Z,IRON,12)
                m.round((u,-2.24,h),(u,2.24,h),.83,Z,PIPE,8)
            for u in (36.7,61.17,78.45):
                m.turn((u,0,163.71),[(0,2.1),(2.77,2.1)],IRON,12,axes=(Y,Z,X))


def water_cistern(m):
    """A removable bowser fitted to the timber trailer, measured at LOD 0.

    The original bed is 147 by 78 inside, deck about 5 above the model
    origin, top rail at 44. The drawbar faces +X. The queue meets the
    double tap at the opposite end, below the level of the axle bed.
    """
    k = m.lod
    if k == 3:
        m.turn((0,0,49),[(-95,21),(-82,34),(25,34),(40,21)],
               IRON,10,axes=(Y,Z*.844,X))
        m.box((-111,0,19.5),(16,48,63),IRON)
        return
    n = (32,18,10)[k]
    m.section("riveted tank")
    courses = [[(-95,8),(-94.4,17),(-91.7,24),(-88,30),(-84,33),(-79,34.4),
                (24,34.4),(29,33),(33,30),(36.7,24),(39.4,17),(40,8)],
               [(-95,11),(-92,25),(-81,34.35),(26,34.35),(37,25),(40,11)],
               [(-94,16),(-81,34),(26,34),(39,16)]][k]
    m.turn((0,0,49),courses,"bowser",n,-pi/2,axes=(Y,Z*.844,X))
    m.section("cradle and hoop iron")
    for x in (-68,14):
        # A pair of timber saddles underneath the tie straps. Members
        # stay inside the trailer, below the handrail, at all levels.
        if k<2:
            m.box((x,0,14.4),(12,68,19.2),IRON,1.35)
            for s in (-1,1):
                m.beam((x,s*17,21),(x,s*33,32.89),10,9,X,IRON,.7)
        m.turn((x,0,49),[(-1.95,34.92),(1.95,34.92)],EDGE,n,-pi/2,
               axes=(Y,Z*.844,X))
        if not k:
            for sign in (-1,1):
                y = 34.82*sign
                m.box((x,y,45.7),(4.8,1.45,9),IRON,.27)
                for gap in (-1,1):
                    m.round((x,y,46.5+gap*1.75),(x,y+sign*1.46,46.5+gap*1.75),
                            .68,X,PIPE,6)
    m.section("sealed fill port")
    rings = [(75,12),(81.7,12),(82.2,14.39),(84.5,14.39),(86.6,11),(87.33,3)]
    m.turn((-27,0,0),rings if k<2 else [(75,12),(84.4,13),(86.71,5)],IRON,n)
    if k != 2:
        m.round((-27,0,86.5),(-27,0,89.7),1.5,mat=PIPE)
        m.beam((-37,0,89),(-17,0,89),2.04,1.49,Y,EDGE,.46)
        if not k:
            for i in range(8):
                a = i*pi/4
                m.turn((-27+12.72*cos(a),12.72*sin(a),84.02),[(0,.82),(1.52,.82)],PIPE,6)
    # Two bent uprights stand over the drawbar so the water board can
    # fill through the top without having to drop the sides of the cart.
    m.section("driver access")
    for sign in (-1,1):
        y = 11.3*sign
        rail = [(56,y,-2),(56,y,80),(54.8,y,84.4),(51,y,86),(30,y,86),
                (26,y,84.1),(25,y,81),(25,y,74)]
        m.sweep(rail if k<2 else [rail[j] for j in (0,2,5,-1)],
                oval(1.12,1.12,(10,7,5)[k]),Y,EDGE)
        if k<2:
            for z in (15,38):
                m.round((50,y,z),(56,y,z),1.52,Y,IRON)
    for i in range(6):
        h = .5+14.7*i
        m.round((56,-11.3,h),(56,11.3,h),.94,X,IRON,9)

    m.section("return above tailboard")
    # Turn down just clear of the wooden side. The run into the tank
    # leaves an air gap above the tailboard, even at its high corner.
    pipe = [(-91,0,50),(-108,0,50),(-111.4,0,48.7),(-113,0,45),
            (-113,0,8),(-113,0,2)]
    m.sweep(pipe if k<2 else [pipe[j] for j in (0,2,-1)],
            oval(2.25,2.25,(16,9,6)[k]),Y,PIPE)
    m.turn((0,0,50),[(-97.8,4.73),(-93.8,4.73)],EDGE,(16,10,6)[k],axes=(Y,Z,X))
    m.round((-113,-20,1),(-113,20,1),2.31,X,EDGE,16)
    for s in (-1,1):
        y = s*18
        m.round((-103,y,11),(-113,y,11),1.65,Y,IRON)
        m.round((-113,y,1),(-113,y,11),1.57,Y,IRON)
        m.sweep([(-113,y,1),(-122.36,y,1),(-126,y,-2),(-126,y,-11.25)],
                oval(1.42,1.42,(12,7,5)[k]),Y,PIPE)
        m.turn((-119,y,0),[(-.73,2.08),(4,2.08),(5.41,1.13),(7,1.13)],
               IRON,(10,7,5)[k])
        m.beam((-126,y,7),(-117,y,7),2,1.73,Y,BLUE,.57)
        if not k:
            m.turn((-126,y,0),[(-11.84,1.68),(-10,1.68)],EDGE,12)
    if not k:
        for h in (14,41):
            m.turn((-113,0,h),[(0,2.83),(1.8,2.83)],EDGE,12)


def water_jet(m):
    """Full flow in bind pose. The active portion is set by water_jet.rig."""
    from water_jet import LENGTH, RINGS, SPEED, section, speed
    m.section("fall")
    rings = []
    for i in range(RINGS):
        d = section(i)
        # Constant volumetric flow. Cross-section shrinks as v increases.
        r = .91*(SPEED/speed(d))**.5
        ring = []
        n = (14,9,5)[m.lod]
        for j in range(n):
            theta = 2*pi*j/n
            radius = r*(1+.059*sin(theta*3+5*d/LENGTH))
            ring.append(Vector((radius*cos(theta),radius*sin(theta),-d)))
        rings.append(ring)
    m.skin(rings,"rill")
