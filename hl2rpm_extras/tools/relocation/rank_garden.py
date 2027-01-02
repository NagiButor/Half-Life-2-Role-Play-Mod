"""Old cab rank on Terez. The cut-off nose follows the former turning space.

The soil is deeper at the tree end. The two tangent arcs share one
straight edge for a pair of cantilever seats looking at the news window.
"""
from math import atan2, cos, pi, sin

ORIGIN = (-370,49)
SEATS = ((-376,-30),(-336,-30))
SOIL = 16.75


def rim(n):
    # Outer normals at the tangencies of two unequal circles. The south
    # side is straight so the bench stays flush over the full length.
    slope = pi/2-2*atan2(13.,125.)
    for x,y,r,start,end in ((65.,-13.,26.,-pi/2,slope),
                            (-60.,0.,39.,slope,1.5*pi)):
        for i in range(n+1):
            a = start+(end-start)*i/n
            yield (x,y,r,cos(a),sin(a))


def cab_garden(m):
    from mathutils import Vector
    from station_iron import X,Y,IRON,EDGE
    q=m.lod
    steps=(22,12,7,9)[q]
    spec=list(rim(steps))
    def loop(offset,z):
        return [Vector((x+(r+offset)*u,y+(r+offset)*v,z)) for x,y,r,u,v in spec]

    m.section("aggregate")
    if q==3:
        # Independent hulls. A single convex would clip both corners
        # where the bench turns back into the bed.
        m.skin([loop(.15,0),loop(.15,21.4)],IRON)
        m.section("seat hull")
        m.box((14,-51.1,14.),(89.6,20.,4.),IRON)
        return

    # Cross section of the casting, from the recessed toe up to the
    # little water groove under the return, down to soil on the inside.
    profile=[(-9.,0.),(-5.,0.),(-5.,3.),(-3.,3.5),(-.9,15.85),
             (-1.6,16.19),(-1.6,17.1),(.15,17.64),(.65,20.5),(-.26,21.6),
             (-5.,21.6),(-5.87,20.7),(-6.,16.2),(-9.,15.)]
    if q==1:
        profile = [profile[i] for i in (0,1,2,4,7,8,9,10,12)]
    if q==2:
        profile = [profile[i] for i in (0,1,8,10,12)]
    rings = [loop(d,z) for d,z in profile]
    start=len(m.charts)
    m.skin(rings,"aggregate",closed=True)
    # Follow the bends in real distance. Four wraps place the texture
    # seam on the long straight run without mirroring at the other end.
    count=len(spec)
    path=rings[1]
    length=[0.]
    for a,b in zip(path,path[1:]+path[:1]):
        length.append(length[-1]+(b-a).length)
    t=[0.]
    for a,b in zip(rings,rings[1:]+rings[:1]):
        t.append(t[-1]+(a[0]-b[0]).length)
    for j in range(len(profile)):
        for i in range(count):
            m.charts[start+j*count+i]=("aggregate",[
                (length[k]*4./length[-1],.68-t[h]/118.)
                for k,h in ((i,j),(i+1,j),(i+1,j+1),(i,j+1))])

    m.section("soil")
    m.skin([loop(-7.,1.35),loop(-5.8,SOIL)],"potting")
    top=loop(-5.8,SOIL)
    m.charts[-1]=("potting",[(p.x/103.,-p.y/103.) for p in top])

    m.section("seat brackets")
    for x in (-20.,48.):
        m.box((x,-48.,11.),(5.6,25.,4.),IRON,.54)
        if q<2:
            m.beam((x,-34.,3.1),(x,-57.3,10.72),3.9,3.75,X,IRON,.36)
            m.box((x,-37.9,8.46),(7.,4.,12.3),IRON,.53)
    m.section("boards")
    for i,y in enumerate((-43.7,-50.83,-57.96)):
        a=Vector((-31.,y,14.47))
        b=Vector((59.,y,14.47))
        m.beam(a,b,6.52,3.06,Y,"cab_oak",.55)
        if not q:
            for x in (-20.,48.):
                m.round((x,y,15.87),(x,y,16.14),.71,X,EDGE,8)
    if q==0:
        # Repaired lower edge on the old iron shoe. It follows the
        # bearing rather than running under the whole bed.
        m.beam((-26.,-38.16,11.),(54.,-38.16,11.),2.15,2.8,Y,IRON,.31)


# This case is the one described in the letter. Leave the handle and its
# owner together at the end of the seat, clear of the two sit markers.
CASE = (-437, -4)
CASE_YAW = -9
CASE_NOTE = "sq_blue_tie"


def apron_knot(m):
    """Two torn ends of a checked apron around the actual passenger handle.

    The stock case handle runs along X. Its flat is at z 9.09..9.36 and
    y .04..1.17. The first turn sits under it. One end hangs over the
    lock and the shorter end rests on the shoulder of the case.
    """
    from station_iron import X,Y,clip_rect
    q=m.lod
    strap="homespun"
    m.section("loop")
    band=clip_rect(2.04,.28,.06 if not q else 0)
    # Tangents around the narrow cross-section. At low detail the
    # sub-pixel turn under the handle merges into the knot.
    if q < 2:
        m.sweep([(.12,y,z) for y,z in (
            (.52,8.78),(1.27,8.82),(1.53,9.16),(1.37,9.54),(.79,9.73),
            (.13,9.64),(-.22,9.36),(-.24,8.96),(.05,8.79))],band,X,strap,closed=True)
    m.sweep([(-1.19,-.39,9.44),(-.46,-.54,9.51),(.16,-.61,9.46),
             (.78,-.45,9.23),(1.19,-.23,9.18)] if not q else
            [(-1.15,-.4,9.48),(1.16,-.27,9.2)],
            clip_rect(1.39,1.63,.4 if q < 2 else 0),Y,strap)
    m.section("hanging end")
    edge=clip_rect(3.48,.19,0)
    # Keep the hem clear of the bulge of the suitcase in every LOD.
    path=[(.17,-.72,9.38),(.84,-1.93,8.85),(1.41,-3.96,8.42),(2.12,-5.34,8.16),
          (2.37,-6.13,7.86),(2.46,-6.52,7.01),(2.68,-6.63,4.15),
          (2.6,-6.54,.05),(2.41,-6.81,-3.9),(2.68,-7.04,-6.7)]
    if q == 1:
        path=[path[i] for i in (0,2,4,5,7,9)]
    if q == 2:
        path=[path[i] for i in (0,4,5,9)]
    m.sweep(path,edge,X,strap)
    if q < 2:
        m.section("short end")
        short_tail=[(-.56,-.54,9.34),(-1.52,-1.32,9.17),(-3.,-2.6,8.6),
                    (-3.73,-3.79,8.34),(-5.28,-5.32,7.94),(-5.59,-6.16,7.56),
                    (-5.83,-6.71,6.12),(-5.73,-6.86,3.72)]
        m.sweep(short_tail if not q else [short_tail[i] for i in (0,3,5,6,7)],
                clip_rect(2.37,.2,0),X,strap)


def luggage(m,level,offset):
    from cab_post import reader
    from foundry import path
    from hall import fixed
    x,y=CASE
    centre=(x,y+offset,level+10.)
    fixed(m,"props_c17/suitcase001a",centre,CASE_YAW)
    m.prop(path("blue_tie"),centre,CASE_YAW,solid=0)
    reader(m, CASE_NOTE, "Blue check", (x,y-2+offset,level+19),(10,7,2))


def install(m,level,offset=0,*,distant=False):
    from foundry import path
    x,y=ORIGIN
    y+=offset
    m.prop(path("cab_garden"),(x,y,level),solid=0 if distant else 6)
    # A single trimmed tree at the deep end. Keep the angular canopy
    # low enough to see the booking hall and clock beyond the bridge.
    m.prop("props_foliage/tree_deciduous_03b",(x-60,y,level+SOIL-.15),
           -22,solid=0 if distant else 6)
    if not distant:
        luggage(m,level,offset)
        m.prop("props_foliage/bush2",(x+54,y-12,level+SOIL-.6),124,solid=0,
               fademindist=994,fademaxdist=1390)
