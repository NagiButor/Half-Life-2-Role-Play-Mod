"""Ironwork for the two staircases at the transfer hall.

All the fixings on the inclined parts share the 12-unit tread datum.
The low and high flights of the public stair have different pitches.
There is only one grip, with a horizontal half-turn at the landing.
"""
from math import cos, sin, pi

# Local origin at the nosing of tread one, directly under the rail.
# Each row is the first and last tread *centre*, including tread height.
LOWER = ((6, 0, 8), (150, 0, 104))
UPPER = ((150, -34, 111), (-6, -34, 202))
SERVICE = ((6, 0, 202/26), (306, 0, 202))
GRIP = 37.5
CROWN = 104 + GRIP + 3.5
RADIUS = 17
TANGENT = 159.5


def tread(flight, i):
    a, b = flight
    t = i*12./abs(b[0]-a[0])
    if not 0 <= t <= 1:
        raise ValueError(i)
    return tuple(lo+(hi-lo)*t for lo, hi in zip(a, b))


def _plane(m, span):
    """One smooth collider per run so baggage and NPCs cannot catch."""
    from station_iron import Vector, IRON
    a, b = sorted(span)
    m.skin([[Vector((x+dx, y+dy, z+dz)) for dy, dz in
             ((-2.55, -5), (2.55, -5), (2.55, 40), (-2.55, 40))]
            for (x,y,z), dx in ((a,-3), (b,3))], IRON)


def grain(distances):
    """Turn the chart only at a joint and keep the same joints at every LOD."""
    n = len(distances)
    joints = [0,2,4,7, n-8,n-5,n-3,n-1]
    result = [.055]
    for panel, (start, stop) in enumerate(zip(joints, joints[1:])):
        a, b = distances[start], distances[stop]
        for i in range(start+1, stop+1):
            fraction = (distances[i]-a)/(b-a)
            result.append(.055+.55*(1-fraction if panel % 2 else fraction))
    return result


def _grip(m, xyz):
    """Sweep a moulded hardwood cap on the level and raked portions.

    The cross section stays upright through the U. At the lap of each
    stock length the UV direction reverses on the same timber sample.
    This avoids stretching one cupboard door over a 410-unit railing.
    """
    from station_iron import Vector, Z, WOOD, clip_rect
    q = m.lod
    profile = [(-1.5,-1.46), (1.5,-1.46), (1.54,-.97), (2.08,-.59),
               (2.16,.19), (1.72,.92), (.83,1.26), (-.83,1.26),
               (-1.72,.92), (-2.16,.19), (-2.08,-.59), (-1.54,-.97)]
    if q:
        profile = clip_rect(4.24, 2.83, .71 if q == 1 else 0)
    points = list(map(Vector, xyz))
    loops = []
    for j,p in enumerate(points):
        f = points[min(j+1,len(points)-1)]-p
        b = p-points[max(j-1,0)]
        direction = (f.normalized()+b.normalized()).normalized()
        side = Z.cross(direction).normalized()
        up = direction.cross(side)
        loops.append([p+side*u+up*v for u,v in profile])
    start = len(m.charts)
    m.skin(loops, WOOD)
    along = [0.]
    for a, b in zip(points,points[1:]):
        along.append(along[-1]+(b-a).length)
    vs = grain(along)
    width = len(profile)
    for i in range(len(points)-1):
        for j in range(width):
            k = start+i*width+j
            # Keep grain detail at roughly four texels per unit. Only
            # the broad flat back of the walnut door is used.
            mat, coords = m.charts[k]
            m.charts[k] = mat, tuple((u, vs[i+(slot >= 2)])
                                     for slot,(u,_) in enumerate(coords))


def _newel(m, place, end):
    from station_iron import EDGE, IRON
    x,y,z = place
    q = m.lod
    if end:
        profile = [(-.4,3.65), (1.16,3.65), (1.5,2.72), (6,2.72), (7.4,1.75),
                   (29,1.46), (30.1,2.15), (32.2,2.15), (33.5,1.62),
                   (35.45,2.82), (36.55,2.82)]
        if q:
            profile = [(-.35,3.2), (6,2.7), (8,1.8), (33,1.7), (36.4,2.6)]
        m.turn(place, profile, IRON, (12,8,5)[q])
        if q == 0:
            m.turn(place, ((8.1,1.9),(8.5,2.10),(9.56,2.1),(10,1.89)), EDGE, 10)
            m.turn(place, ((26,1.81),(27.4,1.81)), EDGE, 10)
    else:
        m.turn(place, ((-.3,2.38), (1.45,2.38), (3.35,1.11), (35.96,1.11))
               if not q else ((-.2,1.35),(36.16,1.28)), IRON, (8,6,5)[q])
        if q < 2:
            m.box((x,y,z+24), (3.24,3.24,3.76), EDGE, .49)


def _pickets(m, span, posts):
    from station_iron import Y, EDGE, IRON
    q = m.lod
    a,b = span
    # Shallow shoe hides the welds. The raked bar below it bears the
    # roundels, which repeat the rhythm of the fanlights in the hall.
    def shifted(p,h):
        return (p[0],p[1],p[2]+h)
    for dz,w,h in ((35.46,2.55,1.54),(8.1,1.54,1.69)):
        m.beam(shifted(a,dz),shifted(b,dz),w,h,Y,IRON,.2)
    if q<2:
        m.beam(shifted(a,24.1),shifted(b,24.1),1.2,1.19,Y,IRON)
    for i in range(posts[-1]+1):
        x,y,z = tread(span,i)
        if i in posts:
            _newel(m,(x,y,z),i in (0,posts[-1]))
        else:
            height = 26.9 if q == 2 else 16.04
            m.box((x,y,z+8.26+height/2),(1.27,1.56,height),IRON,.17)
        if i and q<2:
            # A ring in the projecting view makes tangent contact
            # with both sloped rails, irrespective of their pitch.
            mid = tread(span,i-.5)
            dz = (b[2]-a[2])/abs(b[0]-a[0])*12
            centre = (mid[0],y,mid[2]+29.78)
            radius = (11.36/(1+(dz/12.)**2)**.5 - 1.46)/2.
            m.hoop(centre,radius+.06,.98,Y,EDGE,12 if not q else 7,depth=1.36)


def stair_loop(m):
    from station_iron import X, Z, EDGE, IRON, WOOD, circle, arc
    q = m.lod
    if q==3:
        _plane(m, LOWER)
        _plane(m, UPPER)
        # Faceted half-round, stopping just inside the outer edge of the
        # cap. Leave the open well between the flights empty below it.
        from station_iron import Vector
        outline = [(152,2),(161,2),(174,-4),(178,-17),(174,-30),
                   (161,-36),(152,-36)]
        m.skin([[Vector((x,y,z)) for x,y in reversed(outline)]
                for z in (103,147)], IRON)
        return
    m.section("continuous grip")
    # Match the first and last tread elevations rather than sloping a
    # rail from landing to landing. The centre bend is level.
    def bend(height):
        return [(TANGENT+RADIUS*sin(a), -17+RADIUS*cos(a), height)
                for a in arc((16,10,6)[q],0,pi)]
    xyz = [tread(LOWER,i) for i in (0,2,4,6,8,10,11,12)]
    xyz = [(x,y,z+GRIP) for x,y,z in xyz]
    xyz += [(154,0,CROWN-.98)]+bend(CROWN)+[(154,-34,CROWN+1.04)]
    xyz += [(x,y,z+GRIP) for x,y,z in (tread(UPPER,i) for i in (0,1,3,5,7,9,11,13))]
    _grip(m,xyz)
    # A turned button takes the end of the grip past the socket. The
    # posts at the landing have a continuous grip over them instead.
    button = ((36.24,2.41),(36.71,3.21),(37.3,3.38),(38.5,3.1),
              (39.35,2.28),(39.73,1.16)) if q == 0 else (
                  (36.18,2.44),(37.42,3.34),(39.56,1.57))
    for end in (LOWER[0],UPPER[-1]):
        m.turn(end, button, WOOD, (14,8,5)[q])
    m.section("lower panels")
    _pickets(m, LOWER, (0,4,8,12))
    m.section("upper panels")
    _pickets(m, UPPER, (0,4,9,13))
    m.section("wreath")
    for h in ((8.1,24.1,35.46) if q<2 else (8.1,35.46)):
        path = [(150,0,104+h), (154,0,106.52+h)]
        path += bend(CROWN-GRIP+h)+[(154,-34,108.54+h),(150,-34,111+h)]
        m.sweep(path,circle(.93 if h>34 else .77,(8,6,4)[q]),Z,IRON)
    for a in arc(4,0,pi):
        x,y = TANGENT+RADIUS*sin(a),-17+RADIUS*cos(a)
        m.round((x,y,115.6),(x,y,142.9),.87,X,IRON)
        if abs(a-pi*.5)<.01:
            m.turn((x,y,104),[(-.3,3.1),(1.22,3.1),(3,1.46),(12,1.46)],EDGE, (10,7,5)[q])


def service_rail(m):
    """Steel pipe in the staff stair, fixed directly to the tread centres."""
    from station_iron import Y, IRON, EDGE, circle
    q = m.lod
    if q==3:
        _plane(m, SERVICE)
        return
    m.section("pipe and footplates")
    a,b = SERVICE
    r = (b[2]-a[2])/300
    for i in range(0,26,5):
        x,y,z = tread(SERVICE,i)
        m.round((x,y,z+.5),(x,y,z+37.48),1.42,Y,IRON,9)
        m.turn((x,y,z),((-.3,3.57),(.88,3.57),(1.76,2.06),(3.83,2.06)),
               EDGE,(12,8,5)[q])
        if not q:
            for offset in (-2.72,2.72):
                m.turn((x+offset,y,z), ((.73,.41),(1.3,.41)),IRON,6)
    for h in (18,37.5):
        path = [(x,0,z+h) for x,_,z in (a,b)]
        m.sweep(path,circle(1.57 if h>20 else 1.01,(12,8,5)[q]),Y,EDGE)
        if q<2:
            for i in range(0,26,5):
                x,y,z = tread(SERVICE,i)
                m.round((x-2.47,y,z+h-r*2.47),(x+2.47,y,z+h+r*2.47),
                        1.96 if h>20 else 1.46,Y,IRON)
