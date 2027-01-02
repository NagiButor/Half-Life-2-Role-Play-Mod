"""Patterns for the West Station canopy and ticket hall. Units are HU.

The fixed rail is Valve's trainstation/handrail_64decoration001a. The
newel is specific to this station. The redundant second lamp socket
has been capped just above the handrail.
"""
from math import cos, pi, sin

from mathutils import Vector
from station_iron import IRON, EDGE, X, Y, Z, clip_rect, curve


def post(m, live):
    q = m.lod
    sides = (16, 10, 6, 8)[q]
    if q == 3:
        # Single convex collision sleeve. Keep the floor clear either side
        # of the socket and avoid projecting the lamp hull onto people's feet.
        m.turn((0, 0, 0), [(0, 3.7), (74 if live else 43, 3.7)], IRON, sides)
        return
    m.section("shoe")
    foot = [(0, 4.26), (1.1, 4.26), (1.49, 3.67), (2., 3.67), (2.53, 3.18),
            (3.3, 3.18), (3.73, 2.61), (7, 2.41), (8.2, 2.74),
            (8.86, 2.68), (9.58, 2.14), (10.4, 1.93)]
    m.turn((0,0,0), (foot, [foot[i] for i in (0,1,4,7,10,11)], foot[::11])[q],
           IRON, sides, pi/sides)
    m.section("stem")
    m.turn((0,0,0), [(10.4, 1.93), (36., 1.51), (39., 1.88)], IRON, sides)
    # Sleeve covering the joint with the tubular rail, pointing east.
    m.round((.6,0,37.5), (4.86,0,37.5), 1.93, Y, IRON, 12)
    if q != 2:
        m.round((4.13,0,37.5), (4.84,0,37.5), 2.1, Y, "ferrule", 12)
        for z in (10.56, 35.8):
            r = 2.26 if z < 20 else 1.95
            m.turn((0,0,z), [(0,r), (.7,r), (1.,r-.29)], "ferrule", sides)
    if not q:
        for i in range(8):
            a = 2*pi*i/8.
            m.round((1.87*cos(a), 1.87*sin(a), 11.1), (1.51*cos(a), 1.51*sin(a), 36.3),
                    .24, X, IRON, 5)
        for side in (-1,1):
            m.round((0,side*3.52, .91), (0,side*3.52, 1.62), .45, X, EDGE, 6)
    if not live:
        m.section("blanking plug")
        lip = [(39,1.88), (39.6,2.59), (41,2.59), (42,2.07), (42.62,1.18)]
        m.turn((0,0,0), lip if q == 0 else [lip[0],lip[2],lip[-1]], IRON, sides)
        if q < 2:
            m.turn((0,0,0), [(42.57,.8), (43.1,.8)], "ferrule", 6)
        return
    m.section("standard")
    profile = [(39,1.88), (40.2,2.63), (40.82,2.63), (41.3,2.06), (42.5,1.43),
               (60.,1.11), (60.84,1.66), (61.35,1.66), (62.,1.25),
               (62.8,1.25), (64.,2.84), (64.68,3.72)]
    if q:
        profile = [profile[i] for i in ((0,2,4,5,8,10,11) if q == 1 else (0,5,11))]
    m.turn((0,0,0), profile, IRON, sides)
    m.turn((0,0,0), [(64.68,3.72), (65.25,3.94), (66.2,3.94)], "ferrule", sides)
    m.section("opal")
    # An acorn shade, not an additive sprite. The lamp and socket
    # occlude each other when looking back from the office.
    glass = [(66.2,3.57), (67.5,4.46), (69.7,5.16), (71.5,5.29),
             (73.5,4.91), (75.4,3.52), (76.63,1.89), (77.65,1.02), (78.8,.5)]
    m.turn((0,0,0), glass[::(1,2,4)[q]], "opal", sides, pi/sides)
    # Four brass straps protect the glass from suitcase handles. The
    # small retaining nut caps the top of the removable shade.
    if q < 2:
        m.turn((0,0,0), [(77.35,1.23), (78.69,1.23), (79.17,.68)], IRON, sides)
        for i in range(4):
            a = (i+.5)*pi/2
            ribs = [(66.17,3.86), (67.7,4.84), (69.8,5.42), (71.5,5.53),
                    (73.8,5.04), (75.71,3.65), (76.99,1.87), (78.1,1.09)]
            path = [(r*cos(a),r*sin(a),z) for z,r in ribs]
            m.sweep(path, clip_rect(.36,.48), Vector((-sin(a),cos(a),0)), IRON)
    if not q:
        for i in range(4):
            a = (i+.5)*pi/2
            m.round((3.3*cos(a),3.3*sin(a),65.64), (4.4*cos(a),4.4*sin(a),65.64),
                    .29, Z, IRON, 6)


def booking_lamp(m):
    post(m, True)


def booking_cap(m):
    post(m, False)


def booking_name(m):
    """Porcelain channel letters on the existing canopy ironwork.

    These are the sign painter's measured outlines. Each letter has its own
    perimeter, depth, and end grain. No font, sprites or alpha cutouts.
    """
    q = m.lod
    count = (11, 6, 4)[q]
    widths = dict(W=21, E=12, S=13, T=14, A=16, I=3.3, O=14, N=14, **{" ": 5})
    legend = "WEST STATION"
    gap = 4.
    left = -.5*(sum(widths[c] for c in legend) + gap*(len(legend)-1))
    face = "porcelain"
    m.section("fascia")
    # x, z are in sign space. The back sits on the iron tablet at local y=0.
    def contour(points, depth=1.84):
        twice = sum(a*d-b*c for (a,b),(c,d) in zip(points, points[1:]+points[:1]))
        if twice < 0:
            points = points[::-1]
        m.skin([[Vector((left+x, -y, z-9)) for x,z in points] for y in (0.,depth)], face)

    for character in legend:
        w = widths[character]
        if character == "W":
            contour([(0,18),(3.24,18),(6.1,5),(9,18),(12,18),(14.9,5),(17.76,18),
                     (21,18),(16.7,0),(13.4,0),(10.5,12),(7.6,0),(4.3,0)])
        elif character == "E":
            contour([(0,0),(12,0),(12,2.7),(3.2,2.7),(3.2,7.87),(10.4,7.87),
                     (10.4,10.5),(3.2,10.5),(3.2,15.3),(12,15.3),(12,18),(0,18)])
        elif character == "T":
            contour([(5.4,0),(8.6,0),(8.6,15.3),(14,15.3),(14,18),(0,18),(0,15.3),(5.4,15.3)])
        elif character == "A":
            contour([(0,0),(3.45,0),(8,14.22),(12.55,0),(16,0),(9.86,18),(6.14,18)])
            contour([(4.55,4.2),(11.45,4.2),(10.55,6.78),(5.45,6.78)], 1.62)
        elif character == "N":
            contour([(0,0),(3,0),(3,12.5),(10.83,0),(14,0),(14,18),(11,18),(11,5.5),
                     (3.17,18),(0,18)])
        elif character == "I":
            contour([(0,0),(w,0),(w,18),(0,18)])
        elif character == "O":
            pts = []
            for k in range(count*3):
                a = k*2*pi/(count*3)
                pts.append((left+7+5.60*cos(a), -.92, 7.75*sin(a)))
            m.sweep(pts, clip_rect(1.84, 2.97, .24 if not q else 0), Y, face, closed=True)
        elif character == "S":
            segs = [[(11.52,14.3),(9.17,18.81),(1.66,17.25),(1.66,13.45)],
                    [(1.66,13.45),(1.66,8.38),(11.47,10.54),(11.47,5.1)],
                    [(11.47,5.1),(11.47,1.03),(4.23,-.82),(1.14,3.8)]]
            pts = []
            for seg in segs:
                block = curve([(left+x,-.92,z-9) for x,z in seg], count)
                pts += block[1:] if pts else block
            m.sweep(pts, clip_rect(1.84, 2.93, .24 if not q else 0), Y, face)
        left += w+gap


def booking_span(m):
    """Cast elliptical tie over the first bay, on two flat pier beds.

    The centre is 132 above the walking surface. The abaci start to
    broaden at +32 and the soffit is at +50. The two spandrel wheels
    and the front bead clear the longitudinal stock brackets.
    """
    from math import sqrt
    from station_iron import circle
    lod = m.lod
    steps = (48, 28, 18)[lod]

    def rise(x):
        return -32+64*sqrt(max(0., 1-(x/151.)**2))

    def rib(y):
        return [(151*cos(i*pi/steps),y,-32+64*sin(i*pi/steps))
                for i in range(steps+1)]

    m.section("tie beam and spring shoes")
    m.beam((-148,0,47), (148,0,47), 10, 6, Y, EDGE, .65)
    m.sweep(rib(0), clip_rect(6.8,5.8,.64 if not lod else 0), Y, IRON)
    for s in (-1,1):
        m.box((s*153, 0,-5), (4,14,60), EDGE, .6)
        m.box((s*149.5,0,-33), (11,16,5), IRON, .65)
        m.beam((s*149,0,23), (s*143,0,45), 7, 6, Y, EDGE, .55)
        # The eyes are held between the curved and straight flanges.
        for u in (73,112,135):
            m.beam((s*u,0,rise(u)+1.25),(s*u,0,44.4),5,3.6,Y,EDGE,.5)
        if lod < 2:
            for x,r in ((91,10.35),(123.5,8.2)):
                # The iron rings are tangent to the top flange.
                m.hoop((s*x,0,44-r-.95),r,2.4,Y,IRON,18 if not lod else 12,depth=4)
            m.sweep([(s*x,0,z) for x,z in
                     ((152,-13),(145,-6),(137,6),(129,15),
                      (126,21),(123.5,26.7))],
                    clip_rect(3.5,3.2), Y, EDGE)
            # Draw the fork into the heel of the ring. The springing
            # post and the angled strut share a pinned joint.
            m.round((s*135,-3.2,8.25), (s*135,3.2,8.25), 2.17, X, IRON, 10)
        if not lod:
            for y in (-4.2,4.2):
                for u in (73,112,135):
                    m.round((s*u,0,rise(u)+1),(s*u,y,rise(u)+1),1.18,
                            X,"ferrule",8)

    m.section("riveted arris")
    if lod < 2:
        for y in (-3.32,3.32):
            m.sweep(rib(y), circle(.94,6 if not lod else 4),Y,EDGE)
        m.box((0,0,37.5),(14,8.25,20), EDGE, .38)

    # Railway wheel and paired wings, relief only on the platform side.
    # The projecting hub and the end cover are flush at viewing distance.
    m.section("winged wheel")
    if lod < 2:
        n=22 if not lod else 12
        m.hoop((0,5.2,37),8.8,2.,Y,IRON,n,depth=3.1)
        m.turn((0,3.85,37),[(0,4.2),(2.,4.2),(2.4,3.4),(3.8,2.8)],
               "ferrule", 12 if not lod else 8, axes=(X,-Z,Y))
        for i in range(4):
            x,z=8.5*cos(i*pi/4),8.5*sin(i*pi/4)
            m.beam((-x,5.4,37-z),(x,5.4,37+z),1.6,1.25,Y,IRON)
        for side in (-1,1):
            for row in range(3 if not lod else 2):
                path=[(side*x,5.28,z) for x,z in ((8,38-row*3.15),
                       (16,38-row*3.15),(30-row*2,41.6-row*3.15),
                       (53-row*8,43.6-row*3.15))]
                # The rolled lip catches the light at grazing angles.
                m.sweep(path,clip_rect(1.65,2.24,.42 if not lod else 0),Y,"ferrule")
                if not lod:
                    m.sweep([(x,5.8,z-1) for x,_,z in path],
                            circle(.42,5),Y,IRON)

def booking_exchange(m):
    """Pair of public phones below the last working reading light.

    Local Y faces out into the room. The paired cabinets stand 24 units
    from the ashlar. Mortises behind them still take the obsolete oak
    console. The lead above the arch runs to the sorting room.
    """
    from station_iron import ZINC, circle
    q = m.lod
    oak = "booking_oak"
    brass = "ferrule"
    m.section("curved sounding board and folded rim")
    n = (10, 5, 2)[q]
    edge = []
    for side in (1, -1):
        a = 0 if side == 1 else pi/2
        edge.extend([(side*33+9*cos(a+pi*i/(2*n)), 39+9*sin(a+pi*i/(2*n)))
                     for i in range(n+1)])
    plan = [(-42,0), (42,0), *edge]
    # The pendant's stem seats on the flat underside.
    m.skin([[Vector((x,y,z)) for x,y in plan] for z in (82,85.5)],oak)
    lip = [(42,0,83.3), *((x,y,83.3) for x,y in edge), (-42,0,83.3)]
    m.sweep(lip,clip_rect(6,1.9,.4 if not q else 0),Z,IRON)
    if q<2:
        m.sweep([(x,y,z+1.6) for x,y,z in lip],circle(1.17,7 if not q else 4),Z,brass)
    m.section("cheek brackets")
    for s in (-1,1):
        u = 38*s
        m.box((u,1.6,62),(5.2,3.2,40),IRON,.5)
        m.beam((u,2,80.1),(u,40,80.1),3.35,4,X,IRON,.44)
        # Tangency to the shoe and the soffit, separate from the case
        # opening below the damaged set.
        r = (15,8,3)[q]
        path=[(u,37-33*cos(a*pi/(2*r)),47+32*sin(a*pi/(2*r))) for a in range(r+1)]
        m.sweep(path,clip_rect(2.6,3.5,.35 if not q else 0),X,IRON)
        if q<2:
            m.hoop((u,10,73),5.35,1.68,X,IRON,14 if not q else 9,depth=2.5)
            m.turn((u,1.6,41),[(0,1.5),(2,2.8),(5,2.25),(6,1.7)],brass,8)
        # 9.59 units from the payphone pivot to the wall mounting face.
        u=24*s
        m.box((u,2.4,52.5),(22,4.8,47),oak,.7)
        for h in (35,67):
            m.box((u,9.58,h),(12,9.8,5),IRON,.38)
        if not q:
            for h in (32,73):
                for off in (-8,8):
                    m.turn((u+off,4.7,h),[(0,1.28),(.48,1.22),(.84,.72)],brass,7,axes=(X,-Z,Y))
    m.section("boarding to the parcels conduit")
    # One cast junction box. A pair of fused drops survives but the
    # cut jumper stops above the directory card.
    m.box((-32,3.1,111),(16,6.2,21),IRON,1.)
    m.box((-32,6.8,111),(14.9,1.5,19),ZINC,.6)
    m.sweep([(-40,4,114),(-59,4,114),(-63,5,114),(-66,8,114),
             (-67,12,114),(-67,31,114),(-67,35,116),(-67,37,120),
             (-67,37,128),(-66,37,131),(-61.5,37,135),(-61.5,37,152),
             (-62.5,38,155),(-66,41,157),(-67,46,158),
             (-67,246,158),(-67,251,158),(-69,255,158),(-73,256,158)],
            circle(1.14,(9,6,4)[q]),Vector((.46,.85,.52)).normalized(),IRON)
    if q == 2:
        return
    for v in (61,151,231):
        m.box((-72,v,158),(2,4.2,12),IRON)
        m.box((-69,v,158),(4.4,3.8,4.3),ZINC,.3)
        m.round((-67,v-1.9,158),(-67,v+1.9,158),1.69,X,ZINC)
    for h in (108,182):
        m.round((-67,h-1.6,158),(-67,h+1.6,158),1.37,X,ZINC)
    m.sweep([(-36,4,101),(-36,4,94),(-33,4,91),(-27,4,91),(-24,4,88),
             (-24,4,79),(-24,6,77),(-24,10,77),(-24,13,74),(-24,14.6,68)],
            circle(.86,7 if not q else 5),Vector((1,1,0)).normalized(),IRON)
    m.sweep([(-28,3.9,101),(-28,3.9,98),(-26,3.9,96),(-23,3.9,95),
             (20,3.9,95),(23,3.9,93),(24,3.9,90),(24,3.9,80),
             (24,6,77),(24,10,77),(24,13,74),(24,14.5,68)],
            circle(.83,7 if not q else 5),Vector((1,1,0)).normalized(),IRON)
    m.box((0,1.7,95),(3.2,3.5,8),ZINC,.26)
    if not q:
        for u in (-37,-27):
            for h in (104,118):
                m.turn((u,7.38,h),[(0,1),(.6,.97),(.8,.64)],brass,6,axes=(X,-Z,Y))
        # Two spare porcelain buttons, one connection severed.
        for u in (-12,12):
            m.turn((u,0,71),[(0,1.4),(.97,1.7),(1.4,1.21),(2.1,1.39),
                             (2.94,1.05)],"porcelain",9,axes=(X,-Z,Y))
        m.sweep([(12,2.8,71),(12,3.8,68),(11,4,66),(9,4,65),
                 (8,4,63)],circle(.46,5),Y,IRON)

def booking_lantern(m):
    """Z=0 is the soffit of the 288 by 264 hall opening.

    The four diagonal ribs collect the corners of the plaster hood. An
    ellipse of rolled angles bears the glazing bars. The old central
    vent is blind now, with the clock fed through its bottom flange.
    """
    from station_iron import STONE, ZINC, circle
    q = m.lod
    n = (64, 32, 16)[q]
    brass = "ferrule"
    # Start at a diagonal rib so the UV closure falls under the casting.
    angles = [pi/4 + i*2*pi/n for i in range(n)]
    def point(a, w, d, z, rect=0):
        c,s = cos(a), sin(a)
        k = 1+rect*(1/max(abs(c),abs(s))-1)
        return Vector((w*k*c,d*k*s,z))
    def ring(profile, mat=IRON):
        m.skin([[point(a,*p) for p in profile] for a in angles], mat, closed=True)

    m.section("plaster hood and spring course")
    # The flat external back is hidden in the roof curb. The lowest
    # return projects below the joint with the rectangular ceiling.
    if not q:
        soffit = [(143,131,1,1),(140,128,2,1),(140,128,8,1),
                  (139,127,10,.98),(138,126,13,.96),(137,125,16,.92),
                  (135,123,23,.80),(131,119,30,.61),(126,114,36,.36),
                  (121,109,40,.11),(118,106,42),(116,104,46)]
    else:
        soffit = [(143,131,1,1),(140,128,9,1),(135,123,23,.8),
                  (126,114,36,.36),(116,104,46)]
    ring([*soffit, (116,104,51),(144.4,132.4,51,1),(144.4,132.4,1,1)],"limewash")
    ring([(146,134,-2,1),(142,130,-2,1),(140,128,0,1),(140,128,3,1),
          (144,132,3,1),(146,134,-.3,1)],STONE)
    m.section("elliptical spring and lantern curb")
    ring([(111,99,43),(111,99,48),(114,102,51),(114,102,74),
          (110,98,77),(110,98,83),(113,101,86),(116,104,88),
          (120,108,88),(120,108,45)])
    if q<2:
        ring([(109,97,44.5),(107,95,46),(109,97,47.5),(111.2,99.2,47.5),
              (111.2,99.2,44.5)],brass)
        ring([(113,101,61),(112,100,62),(112,100,68),(114.3,102.3,69),
              (114.3,102.3,61)],ZINC)
    for i in range(8):
        a = i*pi/4
        across = Vector((-sin(a), cos(a), 0))
        # The lower braces meet the four piers and four girder centres.
        pts = [point(a, 141,129,.4,1),point(a,138,126,9,1),
               point(a,132,120,22,.78),point(a,124,112,34,.36),
               point(a,116,104,40),point(a,112,100,46)]
        m.sweep(pts,clip_rect(6.1 if i%2 else 4.1,5.3,.68 if not q else 0),across,STONE)
        start = point(a,112,100,48)
        m.beam(start,start+Z*30,6.3,4.8,across,IRON,.5)
        if not q:
            m.round(start-Z*1.4,start+Z*2.2,4.7,X,brass)
            m.round(start+Z*25,start+Z*29,4.7,X,brass)

    m.section("rolled glazing bars")
    # Each ring crosses the webs just below the single pane in the VMF.
    # The leading of a radial roof terminates on the inner angle instead
    # of forming sixteen pointed shards at the pendant.
    for radius in ((.48,.78) if q<2 else (.78,)):
        w,d = 111*radius,99*radius
        ring([(w-1,d-1,84.5),(w+1,d+1,84.5),(w+1,d+1,88),(w-1,d-1,88)])
    for i in range(16):
        a = i*pi/8
        across = Vector((-sin(a),cos(a),0))
        outer = point(a,114,102,86)
        m.beam(point(a,15,15,86),outer, 1.96 if i%2 else 3.2,4,across)
        if i%2==0:
            rail = [point(a,111,99,74),point(a,104,92,75),
                    point(a,88,78,79),point(a,64,57,82),point(a,16,16,83)]
            m.sweep(rail,clip_rect(2.8,3.4),across)
            if q<2:
                for r in (.78,.94):
                    u = point(a,111*r,99*r,80 if r<.9 else 77)
                    m.round(u,u+Z*(85-u.z),1.05,X,IRON,6)
    m.section("vent cap and conduit drop")
    m.turn((0,0,0),[(71,11),(73,15),(75,15),(77,18),(79,18),(79.8,17),
                    (87,17),(88,15)],IRON,n//2)
    m.turn((0,0,0),[(65,3),(67,5.6),(69,6.4),(71,9),(72,9)],brass,n//2)
    m.section("double sided hall clock")
    # Both stock clock bodies are four units deep. Their closed backs
    # meet opposite faces of the cast drum, leaving the hands clear.
    # Two broad straps brace the crown where the chain used to hang.
    centre = Vector((0,0,-15))
    ncase = (48,32,24)[q]
    m.turn(centre, [(-3.32,33.2),(-2.5,34),(2.5,34),(3.32,33.2)],
           IRON,ncase,axes=(X,-Z,Y))
    for s in (-1,1):
        m.hoop(centre+Y*(4.61*s),32.55,2.5,Y,IRON,ncase,depth=3.16)
        if q<2:
            m.hoop(centre+Y*(6.2*s),32.62,.94,Y,brass,ncase,depth=.69)
        m.beam((0,0,49),(19*s,0,12),3.8,3.25,Y,IRON,.46)
        m.turn((19*s,0,11.5), [(-4,2.15),(-2.3,2.65),(2.3,2.65),(4,2.15)],
               brass,(10,8,6)[q],axes=(X,-Z,Y))
    m.turn((0,0,0),[(17,5.8),(21,5.8),(24,3.5),(28,2.3),
                    (60,2.3),(63,3.2),(66,3.2)],IRON,(14,9,6)[q])
    if q<2:
        for z in (21,47,60):
            m.round((0,0,z),(0,0,z+2.8),3.94,X,brass,9)
        # The clock circuit branches from the old vent cap.
        m.sweep([(4,0,69),(5.4,0,66),(5.2,0,58),(2.5,0,49),
                 (3.5,0,38),(3,0,27),(2,0,22)],circle(.52,5),Y,IRON)
    if not q:
        for i in range(8):
            a = i*pi/4
            s = point(a,12,12,72)
            m.round(s,s+Z*2,1.12,X,brass,6)


def booking_gate(m):
    """Old parcels gate mechanically pinned open after the inspection line moved.

    Looking from the hall, each of the two leaves stacks against a
    55.5 HU half reveal. Local -Y faces the customer. The trolley
    runs inside a slotted guide. There is no solid across the floor.
    """
    from station_iron import circle
    q = m.lod
    brass = "ferrule"
    if q == 3:
        # The origin lies in empty space. Keep these three convexes
        # separate or players and AI will hit an invisible wall.
        for side in (-1,1):
            m.box((side*50.25,-.65,63.9), (10.5,6.2,127.8))
        m.box((0,0,130.5),(111,5.3,5))
        return
    m.section("slotted overhead channel")
    if q<2:
        m.box((0,0,132.41),(111,5.4,1.18),IRON,.18)
        for side in (-1,1):
            m.box((0,side*2.39,129.86),(111,.62,3.92),IRON,.12)
            m.box((0,side*1.56,127.57),(111,2.28,.66),EDGE,.12)
        for x in (-52,-26,0,26,52):
            m.box((x,-2.91,130.19),(3.8,.42,4.8),IRON,.14)
            if not q:
                for z in (129.06,131.37):
                    m.round((x,-3.12,z),(x,-3.56,z),.52,X,EDGE,6)
    else:
        m.box((0,0,130.2),(111,5.4,5.6))
    # A low, bevelled fold-over guide. Porters can still roll a loaded
    # trolley through the central aisle.
    if q<2:
        m.sweep([(-55.5,0,.02),(55.5,0,.02)],
                [(-2.8,0),(2.8,0),(1.2,.6),(-1.2,.6)],Y,EDGE)
        m.box((0,0,.81),(111,.72,.38),IRON,.08)
    for s in (-1,1):
        m.section("held leaf" if s<0 else "lock leaf")
        lead = s*46.28
        m.box((s*54.94,0,64.36),(1.12,4.18,126.22),IRON,.17)
        m.box((lead,0,64.1),(2.48,3.36,125.7),IRON,.31)
        if q==2:
            for i in range(4):
                m.box((s*(48.04+i*1.92),0,64.1),(1.33,1.83,125.7),IRON)
            m.box((lead,-2.13,59),(2.96,1.03,14),brass)
            continue
        # Six sliding uprights per leaf, two rows of crossing straps
        # either side of their pivot line. Pins face the public side.
        uprights = [s*(53.81-i*1.14) for i in range(6)]
        for x in uprights:
            m.box((x,0,64.1),(.65,1.46,125.7),IRON,.115)
        for z in (24,63,102):
            for i in range(4):
                a,b = uprights[i],uprights[i+2]
                y = -1.34 if i%2 else -.94
                if i%2:
                    a,b = b,a
                m.beam((a,y,z-13),(b,y,z+13),.36,.79,Y,EDGE)
            if not q:
                for k in (1,2,3):
                    x=(uprights[k]+uprights[k+1])*.5
                    m.turn((x,-1.73,z+(6.5 if k%2 else -6.5)),
                           [(-.12,.6),(.21,.55)],brass,7,axes=(X,-Z,Y))
            m.box((lead,-1.94,z+12),(2.96,.52,3.3),EDGE,.17)
        m.section("overhead carriage")
        for x in (lead, s*52):
            m.box((x,0,127.84),(1.42,.72,2.56),IRON)
            m.turn((x,0,129.79),[(-1.79,1.86),(1.79,1.86)],EDGE,10,axes=(X,-Z,Y))
        m.section("weathered furniture")
        m.box((lead,-2.11,59),(2.9,.86,14.45),IRON,.31)
        # The active leaf carries a bent pull and cylinder. Its opposite
        # carries a plainer vertical keeper and the parked leaf bolt.
        if s>0:
            m.sweep([(lead,-2.4,54),(lead,-4.15,54),(lead,-5.06,55),
                     (lead,-5.06,62),(lead,-4.15,63),(lead,-2.4,63)],
                    circle(.52,9 if not q else 6),X,brass)
            m.turn((lead,-2.65,50.8),[(-.51,1.21),(.12,1.21),(.42,.85)],
                   brass,9,axes=(X,-Z,Y))
            if not q:
                m.box((lead,-3.1,50.8),(.26,.16,.95),IRON)
        else:
            for z in (9,14):
                m.box((lead,-2.26,z),(2.38,1.16,1.66),EDGE,.17)
            m.round((lead,-2.92,.7),(lead,-2.92,18.6),.42,X,brass,7)
            m.round((lead,-2.92,18.5),(lead,-4.9,18.5),.42,X,brass,7)
            m.box((lead,-2.79,58.94),(1.1,.51,10.2),EDGE)
