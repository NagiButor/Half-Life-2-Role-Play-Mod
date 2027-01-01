"""Fittings of Terez viaduct, in Hammer units. Blender is needed for export only."""
from math import cos, pi, sin

HALF_SPAN = 548.
HEEL = 80.
CROWN = 166.
QUEUE = 156.


def soffit(x):
    """Rolled lower flange. The splice at midspan is level."""
    return CROWN-(CROWN-HEEL)*(1.-x/HALF_SPAN)**2


def bearing_girder(m):
    """One half of the clear span, measured from the face of the column.

    The first 42 units run beneath the existing cap. The top chord steps
    up only once clear of it. Each girder has rolled bearings
    on the column and a transverse pair of stiffeners at each floor beam.
    """
    from mathutils import Vector
    from station_iron import X, Y, Z, EDGE, IRON, TIN
    q = m.lod
    stations = (28, 16, 9)[q]
    xs = [HALF_SPAN*i/stations for i in range(stations+1)]
    xs = sorted({*xs, 42.25, 46.25})
    ys = (-1., 1.)

    def ribbon(lo, hi, half_width, mat):
        def profile(x):
            return [Vector((x,y*half_width,f(x))) for y,f in
                    ((-1,lo), (1,lo), (1,hi), (-1,hi))]
        # Tile along the web by distance on the lattice. In particular
        # a tightly spaced pair of sections at the seat must not get
        # an entire metal sheet squeezed between them.
        i = len(m.charts)
        m.skin([profile(x) for x in xs],mat)
        if mat == TIN:
            for j,(x,x2) in enumerate(zip(xs,xs[1:])):
                for k in (1,3):
                    z1,z2 = (lo,hi) if k == 1 else (hi,lo)
                    m.charts[i+j*4+k] = (mat, [(u/118.,-z(u)/118.) for u,z in
                                               ((x,z1),(x,z2),(x2,z2),(x2,z1))])

    def top(x):
        return 168.98 if x < 43 else 201.98

    m.section("rolled bottom chord")
    ribbon(soffit,lambda x: soffit(x)+3., 8., IRON)
    m.section("sheet and upper angle")
    ribbon(lambda x: soffit(x)+2.95,lambda x: top(x)-2.45, 1.36,TIN)
    ribbon(lambda x: top(x)-2.5,top, 7., IRON)
    m.section("end shoe")
    m.box((-7.,0.,94.),(12.,25.,52.),IRON,1.4)
    m.box((4.,0.,77.6),(32.,25.,4.8),EDGE,.8)
    if q == 2:
        return
    m.section("floor beam connections")
    for x in (16.,59.,131.,214.,297.,380.,463.,542.):
        a,b = soffit(x)+2.45,top(x)-2.3
        m.box((x,0.,(a+b)/2),(3.4,12.,b-a),IRON)
        if q:
            continue
        for s in ys:
            m.box((x+3.,s*1.985,(a+b)/2),(6.1,1.45,b-a),IRON)
            for z in (a+5.,b-5.):
                m.round((x+4.1,s*2.66,z),(x+4.1,s*3.77,z),1.14,Z,EDGE,7)
    if q == 0:
        m.section("bearing bolts")
        for s in ys:
            for z in (85.,103.,115.):
                m.round((-6.,s*12.,z),(-6.,s*14.,z),2.,Z,EDGE,6)


def issue_barrier(m):
    """A portable length of queue fence. Ends bend back into weighted feet."""
    from station_iron import X, Y, Z, EDGE, IRON, TIN, circle
    q = m.lod
    run = QUEUE/2
    if q == 3:
        # The upright frame, with open ends around the exit from the queue.
        m.box((0,0,20),(QUEUE+3.,3.2,40.),IRON)
        return
    m.section("tubular frame")
    bend = (8,4,2)[q]
    r = 8.
    rim = [(run,0.,2.)]
    for s in (1.,-1.):
        for j in range(bend+1):
            t = (j/bend if s > 0 else 1.-j/bend)*pi/2
            rim.append((s*(run-r+r*cos(t)),0.,32.+r*sin(t)))
    rim.append((-run,0.,2.))
    m.sweep(rim,circle(1.34,(10,7,4)[q]),Y,EDGE)
    m.round((-run,0,10.3),(run,0,10.3),1.,Y,IRON)
    for x in (-run,run):
        m.box((x,0.,1.1),(7.,21.,2.2),IRON,1.8)
    if q == 2:
        m.round((0,0,10.5),(0,0,39.),.97,Y,IRON)
        return
    m.section("enamel uprights")
    for i in range(-6,7):
        m.round((i*11.45,0,10.6),(i*11.45,0,39.1),.59,Y,EDGE,7)
    if q == 0:
        m.section("restraining clamps")
        for x in (-run,run):
            m.turn((x,0,0),[(2.,3.26),(2.86,3.26),(4.4,2.46),(7.,1.88)],IRON,10)
            for h in (23.,25.9):
                m.round((x,0,h),(x,0,h+1.17),1.43,Y,TIN,10)


def issue_plate(m):
    """Sheet-steel lining around the mounted stock dispenser, front is +X.

    The plinth, the granite string course and the shaft have different
    setbacks. A cable chase and the upper fasteners bear on the shaft.
    """
    from station_iron import X, Y, Z, EDGE, IRON, TIN, clip_rect, circle
    q = m.lod
    shell = "armour"
    m.section("bolted plate")
    m.box((-13.,10.,69.),(3.,93.,138.),shell,1.3)
    m.box((-20.2,10.,94.),(11.3,87.,83.),TIN,.94)
    m.box((-15.,10.,7.),(6.8,99.,14.),IRON,1.12)
    for s in (-1.,1.):
        y = 10.+s*43.
        shoe = [(-9.,y,5.),(-9.,y,84.),(-5.,y,94.),(-5.,y,127.)]
        m.sweep(shoe,clip_rect(6.4,7.9,.72 if not q else 0),Y,shell)
    m.section("drip hood")
    m.beam((-14.,10.,135.),(21.,10.,128.),99.,6.,Y,shell,1.4)
    if q == 2:
        return
    for s in (-1.,1.):
        y = 10.+s*42.9
        m.beam((18.,y,125.),(-5.,y,105.),4.,6.,Y,IRON,.98)
        m.box((-4.18,y,77.2),(4.36,7.6,4.),TIN,.9)
    m.section("power feed")
    # Bend out of a metal shoe below the mouth and return to the back
    # of the plate. The shelf and its moving arm stay unobstructed.
    for i in range(2):
        y = 10.-22.-4.65*i
        h = 23.+4.4*i
        m.sweep([(-10.,y,117.),(-6.,y,109.),(-4.,y,92.),(-4.,y,h+7.),
                 (-4.,y+3.,h+2.),(-4.,y+9.,h),(-4.,6.,h),(-10.,9.,h)],
                circle(1.52,(9,6)[q]),X,IRON)
    if q:
        return
    m.section("folded edges and washers")
    for side in (-1.,1.):
        y = 10.+side*33.
        for h in (10.,63.,100.,125.):
            m.turn((0,y,h),[(-11.64,2.3),(-10.81,2.3),(-10.81,1.44),(-9.5,1.44)],
                   IRON,6,axes=(Y,Z,X))
    for z in (9.,83.,103.):
        m.box((-8.6,-14.,z),(11.9,11.,2.6),TIN,1.)
    m.round((21.,-39.,125.),(21.,59.,125.),1.4,Z,IRON,10)


def issue_standard(m):
    """Weather screen hung off the footway rail above the issue point.

    Its printed face uses the mounted Ministry sheet at the original
    aspect ratio. The faded reverse is unprinted canvas. The hems are
    part of the closed ribbon, including when seen from behind.
    """
    from mathutils import Vector
    from station_iron import X, Y, Z, EDGE, IRON, TIN
    q = m.lod
    m.section("brackets fixed to the parapet")
    for x in (-35.,35.):
        m.box((x,-13.5,230.),(6.,13.,14.),IRON,.85)
        m.beam((x,-11.,229.),(x,0.,257.),4.5,4.,X,IRON,.8)
        m.round((x,0.,246.),(x,0.,268.),1.82,Y,EDGE)
    m.round((-49.,0.,266.),(49.,0.,266.),1.96,Y,IRON,12)
    m.round((-45.,2.3,98.),(45.,2.3,98.),1.35,Y,EDGE)
    m.section("issued cloth")
    count,rows = ((22,8),(13,4),(6,2))[q]
    rings = []
    for i in range(count+1):
        u = i/count
        row = []
        for j in range(rows+1):
            t = j/rows
            # The two weighted edges stay taut. The wind and narrow
            # vertical creases are strongest at the loose centre.
            crease = .8*sin(15.*pi*u+.4*t)+1.46*sin(6.*pi*u)
            y = 2.3*(1.-t)+(4.8+1.9*u+crease)*sin(pi*t)
            row.append(Vector((84.*(u-.5),y,98.+168.*t)))
        rings.append([p+.34*Y for p in row]+[p-.34*Y for p in reversed(row)])
    start = len(m.charts)
    m.skin(rings,"dressing")
    for i in range(count):
        for j in range(rows):
            # Viewed from +Y, screen right is -X.
            m.charts[start+i*2*(rows+1)+j] = ("dispatch",[
                (.998-.996*s/count,.998-.996*t/rows)
                for s,t in ((i,j),(i,j+1),(i+1,j+1),(i+1,j))])
    if q == 0:
        m.section("clamp collars")
        for s in (-1.,1.):
            for x in (43.,47.):
                m.round((s*x,0,266.),(s*(x+1.34),0,266.),2.89,Z,TIN,10)
