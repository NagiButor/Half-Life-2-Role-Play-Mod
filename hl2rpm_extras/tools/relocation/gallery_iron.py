"""Joinery and ironwork of the occupied gallery house on the canal.

The survey datum is the finished floor. The supports and the stair
run are independent of the thin player collision already in the VMF.
The working stair is plain. The upper corridor still has its original
painted uprights and the little brass plates that took the lanterns.
"""
from math import cos, pi, sin

from mathutils import Vector
from quay_joinery import rect

X,Y,Z=Vector((1,0,0)),Vector((0,1,0)),Vector((0,0,1))
METAL,BLUE,OAK,PAINT,PLATE="oxidised","enamel","walnut","joinery","tin"


def gantry_column(m):
    """Cast, tapering support underneath the gallery beams at z=136."""
    k=m.lod
    m.section("plinth and bell")
    m.box((0,0,2),(21,21,4),METAL,1.1)
    m.box((0,0,18),(15,15,28),BLUE,1.75)
    if not k:
        for j in range(4):
            f=(X,Y,-X,-Y)[j]
            r=Z.cross(f)
            p=f*7.4+Z*17.8
            m.beam(p-Z*11.4,p+Z*11.4,1.34,9.,f,METAL,.54)
            m.beam(p-Z*9.8+f*.52,p+Z*9.8+f*.52,1.38,6.5,f,BLUE,.55)
            m.turn(p,[(.9,1.84),(2,1.84),(2.58,1.17)],PLATE,8,axes=(r,Z,f))
    m.box((0,0,33),(18,18,4),METAL,.78)
    profile=[(35,8.4),(37,8.4),(39,6.25),(41,7.39),(43,7.11),(46,5.6),
             (47,5.8),(48,5.8),(49,4.92),(112,4.05),(113,5.2),(114,5.2),
             (115,4.59),(121,6.7),(124,7.1),(125,8.34),(127,8.34),(128,7.26),(131,8.75)]
    if k:
        profile=[(35,8.4),(39,6.3),(42,7.1),(49,4.8),(113,4.),(131,8.75)]
    if k==2:
        profile=[(35,8.4),(45,5.2),(117,4.5),(131,8.75)]
    m.turn((0,0,0),profile,BLUE,(16,10,6)[k])
    if k==0:
        m.section("reeds")
        for j in range(12):
            v=X*cos(pi*j/6)+Y*sin(pi*j/6)
            m.round(v*4.85+Z*49,v*4.1+Z*112,.405,Z.cross(v),BLUE,5)
    m.box((0,0,133.5),(19,19,5),METAL,.95)


def gantry_knee(m):
    """A separate spandrel for each arm of a T or corner. Fix the
    cleat to the side of the shaft and the rib under the rolled beam.
    """
    k=m.lod
    m.section("backplate")
    m.box((5.5,0,115),(3.1,5.4,32),METAL,.58)
    m.box((37,0,134.6),(54,6,2.8),METAL,.5)
    m.section("rib")
    n=(15,8,4)[k]
    path=[(6+55*(1-cos(a*pi/(2*n))),0,99+35*sin(a*pi/(2*n))) for a in range(n+1)]
    m.sweep(path,rect(3,3),Y,BLUE)
    if k==2:
        return
    for x,z,r in ((15.7,126.4,7.05),(29,130.01,3.44)):
        m.hoop((x,0,z),r,1.52,Y,METAL,16 if k==0 else 9,depth=2.31)
    if not k:
        for x,z in ((6,102),(6,114),(6,129),(41,134),(59,134)):
            m.round((x,-3.86,z),(x,3.86,z),1.06,X,PLATE,6)
        m.round((15.7,-2.21,126.4),(15.7,2.21,126.4),2.26,X,PLATE)
        for j in range(4):
            a=j*pi*.5
            m.beam((15.7,0,126.4),(15.7+6.9*cos(a),0,126.4+6.9*sin(a)),1.6,1.1,Y,BLUE)


def standard(m,pt,finial=True,*,slope=0.):
    """The pitch line runs through the nosings, not the back of
    each tread. Shorten the spindle above its shoe by half a rise.
    """
    k=m.lod
    a=Vector(pt)
    profile=[(0,3.15),(3,3.15),(5,2.26),(8,2.26),(9,1.6),(29,1.49),
             (31,2.28),(32,2.28),(34,2.02),(36.5,2.53)]
    if k:
        profile=[(0,3.07),(7,1.87),(32,1.51),(36.5,2.43)]
    m.turn(a,[(z-slope if z>9 else z,r) for z,r in profile],BLUE,(8,6,5)[k])
    if finial and k<2:
        m.turn(a-Z*slope,[(38,2.4),(40.31,2.4),(41.26,1.83),(43.14,2.96),(45.19,2.47),
                          (46.28,.86)] if not k else [(38,2.53),(43,2.89),(46,1.2)],METAL,8 if not k else 6)


def hand(m,p,q):
    m.beam(p+Z*37.37,q+Z*37.37,5,3.67,Y,OAK,.94)
    if m.lod<2:
        m.beam(p+Z*35.28,q+Z*35.28,3.21,1.17,Y,METAL)


def rising(m,steps,run):
    """Both return flights finish at the same rail height as the level
    panels. A short horizontal tail meets the pitch at each end.
    """
    k=m.lod
    length,rise=steps*run,steps*8
    m.section("nosing rail")
    for z,w,h,mat in ((37.37,5,3.67,OAK),(35.28,3.21,1.17,METAL)):
        if k==2 and mat==METAL:
            continue
        a,b=w/2,h/2
        edge=.85 if not k and mat==OAK else 0.
        profile=[(-a,-b),(a,-b),(a,b),(-a,b)] if not edge else [
            (-a+edge,-b),(a-edge,-b),(a,-b+edge),(a,b-edge),
            (a-edge,b),(-a+edge,b),(-a,b-edge),(-a,-b+edge)]
        path=[(0,0,z),(2,0,z),(length-2,0,rise+z),(length,0,rise+z)]
        m.sweep(path,profile,Y,mat)
    m.beam((run*.5,0,13.55),(length-run*.5,0,rise+5.55),2.6,2.32,Y,BLUE)
    def height(x):
        return rise*(x-2)/(length-4)
    for j in range(steps):
        p=X*(run*(j+.5))+Z*(8+8*j)
        drop=p.z-height(p.x)
        if j in (0,steps-1):
            standard(m,p,slope=drop)
            continue
        if k<2 or j%2:
            m.beam(p,p+Z*(36.6-drop),1.92,1.92,X,BLUE)
        if k<2:
            m.turn(p,[(0,2.2),(2,2.2),(4,1.14)],METAL,6)
            m.turn(p,[(16,1.2),(18,2.32),(20,1.2)],METAL,6)
        if not k:
            mid=p+X*(run/2)
            m.beam(mid+Z*9.55,mid+Z*(36.6+height(mid.x)-mid.z),1.23,1.33,X,BLUE)
    if k<2:
        for x,z in ((run*.5,16),(length-run*.5,rise+8)):
            m.round((x,-3.03,z),(x,3.03,z),1.83,X,PLATE,6)


def gantry_flight(m):
    rising(m,10,18)


def gantry_outside(m):
    rising(m,20,16)


def gantry_turn(m):
    """A collared cast corner with a domed oak cap. It encloses
    the two rail ends, including the end grain and both arrises.
    """
    k=m.lod
    m.section("corner plinth")
    m.box((0,0,2.4),(13.6,13.6,5.2),METAL,1.15)
    m.box((0,0,6.4),(11.7,11.7,3.2),BLUE,.85)
    m.box((0,0,20.5),(10.25,10.25,25.6),BLUE,1.36)
    m.box((0,0,33),(12,12,3.3),METAL,.76)
    m.box((0,0,37.45),(11.5,11.5,6),OAK,1.14)
    if k<2:
        m.turn((0,0,0),[(40.38,5.4),(41.75,5.1),(43.25,3.5),(43.7,.87)],OAK,12 if not k else 6)
    if not k:
        for i in range(4):
            f=(X,Y,-X,-Y)[i]
            a=f*5.04+Z*19.7
            m.beam(a-Z*8,a+Z*8,.76,4.25,f,METAL,.27)
            m.round(a+f*.31,a+f*1.04,1.09,Z,PLATE,8)


def traverse(m,length):
    """Rolled rings between rods. Narrow gates have two instead of four."""
    k=m.lod
    m.section("shoe and capping")
    p,q=Vector((0,0,0)),X*length
    hand(m,p,q)
    m.beam(p+Z*4.72,q+Z*4.72,2.63,2.45,Y,BLUE)
    count=max(1,length//52)
    for j in range(count):
        standard(m,X*(j*52+3.3),finial=False)
    standard(m,X*(length-3.3),finial=False)
    m.section("rings")
    divisions=2 if length < 35 else 4
    for j in range(count):
        x=j*52
        a=x+3.3
        b=length-3.3 if j==count-1 else x+55.3
        for i in range(1,divisions):
            if k==2 and i%2:
                continue
            px=a+(b-a)*i/divisions
            m.beam((px,0,5.84),(px,0,35.6),1.55,1.55,X,METAL)
            if not k and i==divisions//2:
                m.turn((px,0,0),[(9,1.17),(10,2.23),(14,1.06),(22,1.03),(24,1.85),(25,.94)],BLUE,6)
        if k:
            continue
        for i in range(divisions):
            px=a+(b-a)*(i+.5)/divisions
            r=(b-a)/(2*divisions)-.58
            m.hoop((px,0,35.13-r),r,1.22,Y,METAL,10,depth=1.47)


def gantry_well(m):
    traverse(m,64)


def gantry_end(m):
    traverse(m,44)


def gantry_half(m):
    traverse(m,26)


def gantry_long(m):
    traverse(m,208)


def gantry_short(m):
    traverse(m,104)


def gantry_return(m):
    traverse(m,52)


def gantry_fan(m):
    """Perforated fan and the deep return at the stair door. In the
    jamb plane 124 x 115 gives 108 x 86 of unobstructed passage. The
    pane behind the fan and the two collision jambs live in the VMF.
    """
    k=m.lod
    m.section("oak passage")
    for s in (-1,1):
        x=s*58
        m.box((x,0,57.5),(8,24,115),OAK,.6)
        for f in (-1,1):
            m.box((s*61.5,f*13.25,47),(14,3.15,94),PAINT,.45)
            m.box((s*61.5,f*15.5,8),(16,2.21,16),BLUE,.6)
            m.box((s*61.5,f*15.5,86),(16,2.21,5),OAK,.57)
            m.box((s*61.5,f*14.52,101),(14,2.74,27),PAINT,.6)
            if k<2:
                for dx in (-4.34,4.34):
                    m.round((s*61.5+dx,f*14.92,16),(s*61.5+dx,f*14.92,84),1.2,X,OAK,8)
                m.box((s*61.5,f*15.45,52),(5,1.66,57),OAK,.38)
                m.box((s*61.5,f*16.08,101),(10,1.33,18),BLUE,.42)
            if k==0:
                ax=Y*f
                m.turn((s*61.5,f*16.49,101),[(0,4.72),(1.57,4.63),(2.22,3.45),
                                            (2.12,3.03),(3.32,1.52)],PLATE,16,axes=(X,-Z*f,ax))
    for f in (-1,1):
        m.box((0,f*13.81,116),(138,4.27,6),OAK,.68)
        m.box((0,f*15.93,120.2),(143,7,3.23),PAINT,.8)
        if not k:
            m.box((0,f*16,122.19),(145,8.42,1.24),BLUE,.38)
    m.box((0,0,88),(108,12,4.4),OAK,.68)
    m.section("elliptical head")
    n=(30,18,12)[k]
    curve=[(54*cos(pi*i/n),89+22.35*sin(pi*i/n)) for i in range(n+1)]
    # Looking along +Y the spandrel runs clockwise. The aperture
    # keeps the same spring when the curved edge is simplified.
    outline=[(-54,115),(54,115),*curve]
    m.skin([[Vector((x,y,z)) for x,z in outline] for y in (-3.66,3.66)],PAINT)
    m.sweep([(x,0,z) for x,z in curve],rect(9.6,3.64),Y,OAK)
    for i in range(1,8):
        a=pi*i/8
        m.beam((10*cos(a),0,89+6*sin(a)),(53.65*cos(a),0,89+22.1*sin(a)),
               3.25,1.76,Y,BLUE,.25)
    m.sweep([(10.61*cos(pi*i/12),0,89+6.33*sin(pi*i/12)) for i in range(13)],
            rect(5.2,2.01),Y,BLUE)
    if k<2:
        m.sweep([(x*.72,0,89+.72*(z-89)) for x,z in curve],rect(2.5,1.4),Y,METAL)
    if k==0:
        for f in (-1,1):
            m.turn((0,f*5.96,88.3),[(0,2.73),(1.1,2.73),(2.18,1.46)],PLATE,12,
                   axes=(X,-Z*f,Y*f))


def gantry_light(m):
    """140 x 140 stair window, model origin in the sill. The central
    pair opens inward. The side lights and the lunette are fixed.
    """
    k=m.lod
    m.section("box frame")
    for s in (-1,1):
        m.box((s*67,0,70),(6.18,12,140.36),OAK,.46)
        m.box((s*70,-8,69),(9,5.5,144),CASE,.77)
    m.box((0,0,2.5),(129,12,5),OAK,.55)
    m.box((0,0,95),(129,13,6),OAK,.65)
    m.box((0,0,137.7),(130,12,4.96),OAK,.54)
    m.beam((-74.5,-8,141),(74.5,-8,141),5,5,Y,CASE,.65)
    for x in (-32,0,32):
        m.box((x,-.38,48),(5.72 if x else 4.42,10.4,87.5),CASE,.61)
        if not k:
            m.box((x,-6.05,48),(2.23,1.54,86.7),OAK,.38)
    if k<2:
        m.section("lights")
        for x in (-48,-16,16,48):
            m.box((x,.32,57.6),(28,7,3.1),OAK,.52)
            for h in (8,89):
                m.beam((x-14.3,-3,h),(x+14.3,-3,h),5,5.8,Y,CASE,.5)
        for x in (-32,32):
            for z in (18,76):
                m.round((x,-6,z),(x,-6,z+7),1.14,Y,METAL,8)
        for x in (-2.91,2.91):
            m.box((x,-6,49),(2.82,1.4,9.5),METAL,.48)
            m.round((x,-6,52),(x,-9,52),.83,X,PLATE,8)
            m.round((x,-9,52),(x,-9,46),.83,X,PLATE,8)
    m.section("transom")
    n=(22,14,10)[k]
    arch=[(64.2*cos(pi*i/n),99+35.2*sin(pi*i/n)) for i in range(n+1)]
    m.skin([[Vector((x,y,z)) for x,z in [(-64,137),(64,137),*arch]]
            for y in (-4.6,4.6)],PAINT)
    m.sweep([(x,-.32,z) for x,z in arch],rect(10.8,4.3),Y,OAK)
    # Radiating muntins pick up the fanlight at the gallery door.
    for j in range(1,6):
        a=pi*j/6
        m.beam((12*cos(a),0,98+7*sin(a)),(63.8*cos(a),0,99+34.8*sin(a)),
               4.9,2.06,Y,PAINT,.48)
    m.sweep([(12*cos(pi*i/12),0,98+7*sin(pi*i/12)) for i in range(13)],rect(7,2.35),Y,OAK)
    if not k:
        for x in (-70,70):
            m.box((x,-10.96,11),(9.5,2.45,23),BLUE,.45)
        m.beam((-78.5,-10.75,144),(78.5,-10.75,144),7.36,3.24,Y,OAK,.64)


# Gallery joinery faces local -Y. Keep the glazing on the original
# plaster tiles, with a real rebate in front of each painted edge.
CASE, SHADE, MASONRY = "casein", "linden", "cutstone"


def casing(m, centre, bottom, top, width, finish, reach=1.):
    """A closed mitred section. The inner bead, flat and drip all turn
    the corner in the same board. No end caps or intersecting jambs.
    """
    if m.lod == 0:
        profile = ((-1.65, -.25), (3.9, -.25), (3.9, 1.91),
                   (3.45, 2.85), (2.07, 2.85), (2.07, 2.34),
                   (.2, 2.34), (.2, 3.61), (-.92, 3.61), (-1.65, 2.54))
    elif m.lod == 1:
        profile = ((-1.65, -.25), (3.9, -.25), (3.9, 2.32),
                   (.65, 2.32), (.65, 3.36), (-1.65, 3.36))
    else:
        profile = ((-1.65, -.25), (3.9, -.25), (3.9, 2.71), (-1.65, 2.71))
    corners = [(-1, bottom, -1), (-1, top, 1), (1, top, 1), (1, bottom, -1)]
    m.skin([[Vector((centre+s*(width/2+u), -v*reach, z+d*u))
             for u, v in profile] for s, z, d in corners], finish, closed=True)


def ledge(m, centre, z, width):
    m.section("sloping drip")
    if not m.lod:
        path = ((.43, -7.2), (.43, .95), (-10.5, .04), (-11.8, -.86),
                (-11.8, -4.3), (-10.4, -4.3), (-10.4, -3.4),
                (-9.55, -3.4), (-9.55, -4.96), (-7.19, -4.96),
                (-6.45, -6.14), (-6.45, -7.2))
    elif m.lod == 1:
        path = ((.43, -7.2), (.43, .95), (-11.8, -.65), (-11.8, -4.7),
                (-6.45, -4.7), (-6.45, -7.2))
    else:
        path = ((.43, -7.2), (.43, .95), (-11.8, -.65), (-11.8, -5.9))
    m.sweep(((centre-width/2, 0, z), (centre+width/2, 0, z)), path, Y, MASONRY)


def sash(m, width, *, blind=False):
    k = m.lod
    m.section("rebated casing")
    casing(m, 0, 49.9, 133.7, width, CASE)
    ledge(m, 0, 45.7, width+15.4)
    m.section("top hung light")
    # Put the grain along the rails. Their ends die inside the putty.
    stop = width/2-1.35
    m.beam((-stop, -1.38, 107.5), (stop, -1.38, 107.5), 3.1, 3.65, Y, CASE, .42)
    if width > 80:
        m.beam((0, -1.89, 51.2), (0, -1.89, 132.4), 4.05, 4.11, Y, CASE, .49)
    if not k:
        m.beam((-stop, -3.17, 106.63), (stop, -3.17, 106.63), 1.15, 1.73, Y, CASE, .24)
        for side in (-1, 1):
            x = side * (width/2-.36)
            for z in (60, 89):
                m.round((x, -3.86, z), (x, -3.86, z+6), .83, X, METAL, 7)
    if blind:
        m.section("broken roller")
        # The right strap caught above the last slat.
        m.beam((-stop-5, -4.51, 135), (stop+5, -4.51, 135), 9.48, 10., Y, SHADE, 1.34)
        if k == 2:
            m.box((0, -4.7, 110), (width, 1.53, 44), SHADE)
        else:
            for j in range(10):
                h = 128.5-j*4.14
                m.beam((-stop, -5.08, h-j*.32), (stop, -5.08, h), 1.73, 3.83, Y, SHADE, .34)
            for side in (-1, 1):
                x = side * width*.34
                m.beam((x, -4.25, 89+side*1.42), (x, -4.25, 131), 1., 1.08, Y, METAL)


def gantry_paired(m):
    sash(m, 98.4)


def gantry_single(m):
    sash(m, 51.2)


def gantry_blind(m):
    sash(m, 51.2, blind=True)


def gantry_frost(m):
    """Two openings in a 176 HU bay. The WC light has its own high sill."""
    m.section("kitchen")
    casing(m, -29.56, 49.9, 133.7, 50.2, CASE)
    m.beam((-53.4, -1.67, 107.5), (-5.6, -1.67, 107.5), 3.42, 3.72, Y, CASE, .42)
    ledge(m, -29.56, 45.7, 67.3)
    m.section("high light")
    casing(m, 42.10, 80.06, 133.7, 19.04, CASE)
    ledge(m, 42.10, 76.06, 34.32)
    if m.lod < 2:
        m.beam((34.1, -1.67, 118), (50.1, -1.67, 118), 3.42, 2.95, Y, CASE, .31)
    if not m.lod:
        m.round((40.28, -2.8, 81), (40.28, -5.7, 81), .71, X, METAL, 6)
        m.round((40.28, -5.7, 81), (44.47, -5.7, 81), .71, Y, METAL, 6)


def gantry_door(m):
    """Framework for the closed tenement doors. The leaf and the
    transom glass are fitted to the opening in the lightmapped wall.
    """
    m.section("door case")
    casing(m, 0, 4.7, 132, 50.7, SHADE, 2.08)
    m.beam((-24.1, -3.19, 108), (24.1, -3.19, 108), 6.3, 5.35, Y, SHADE, .73)
    for x in (-11.7, 0, 11.7):
        m.beam((x, -2.52, 110.57), (x, -2.52, 130.46), 3.4, 1.29, Y, SHADE, .31)
    m.box((0, -5.63, 1.92), (61.3, 12.6, 3.76), MASONRY, .64)
    if m.lod < 2:
        m.section("draught strip")
        m.beam((-32, -5.1, 136.8), (32, -5.1, 136.8), 10.86, 3.98, Y, CASE, .75)
        for side in (-1, 1):
            m.box((side*26.8, -3.3, 10.87), (6.78, 8.2, 14.5), SHADE, .53)
    if not m.lod:
        m.section("lever and keyhole")
        # The fitted 048a escutcheon occupies texels 182..208, 299..362
        # within the 3,67 : 221,509 crop on the 50 x 104 HU leaf.
        x, z = 19.04, 46.0
        m.box((x, -.68, z), (6.83, 1.43, 16.0), METAL, .43)
        m.round((x, -1.24, z+4), (x, -2.25, z+4), 1.81, X, METAL, 9)
        m.round((x, -2.11, z+4), (x, -6.48, z+4), .81, X, METAL, 7)
        m.round((x, -6.46, z+4), (x-8.24, -6.46, z+4), .97, Y, METAL, 8)
        m.round((x, -1.22, z-3.39), (x, -2.03, z-3.39), 1.19, X, METAL, 8)
        for z in (16, 94):
            m.round((-23.74, -4.86, z), (-23.74, -4.86, z+6), .91, X, METAL, 7)


def gantry_verandah(m):
    """A shared landing cantilevered across two kitchen bays.

    The fabricator reused the gallery's uprights on a much shallower
    rolled edge. The handrail curves around both outer corners.
    """
    k = m.lod
    n = (8, 5, 3)[k]
    m.section("rolled parapet")
    def rim(radius):
        pts = [(-147-radius, .19)]
        for side in (-1, 1):
            for i in range(n+1):
                a = (.5*pi) * (i/n if side < 0 else 1-i/n)
                pts.append((side*(147+radius*cos(a)), -45-radius*sin(a)))
        pts.append((147+radius, .19))
        return pts
    def mould(profile, finish):
        # Path from the left jamb to the right jamb. The perimeter
        # profiles below use depth relative to the outside nose.
        m.sweep([(x, y, 0) for x, y in rim(16)], profile, Z, finish)
    bottom = [(r, z) for r, z in ((16,-10), (18,-7.7), (18,-2), (16,0))]
    if k:
        bottom = [(17,-10), (17,0)]
    m.skin([[Vector((x, y, z)) for x,y in rim(r)] for r,z in bottom], MASONRY)
    mould(((37,-.5), (38,-1.8), (41,-1.8), (42,-.4),
           (42,1.31), (37,1.31)) if not k else ((37,-1.6), (41.5,-1.6), (41.5,1.6), (37,1.6)), BLUE)
    mould(((4,-1), (6,-1), (6,1), (4,1)), METAL)
    m.section("square standards")
    for s in (-1, 1):
        for y in (-4,-23,-44):
            x = 163*s
            m.beam((x,y,0),(x,y,39),2.7,2.7,X,BLUE)
        if k<2:
            for i in (1,2):
                a = i*pi/6
                m.beam((s*(147+16*cos(a)),-45-16*sin(a),4),
                       (s*(147+16*cos(a)),-45-16*sin(a),38),1.8,1.8,X,BLUE)
    for i in range(25):
        if k == 2 and i%2:
            continue
        post = i%4 == 0
        x = (i-12)*12.23
        w = 3.28 if post else 1.75
        m.beam((x,-61,0 if post else 5),(x,-61,38.8),w,w,X,BLUE)
        if post and not k:
            m.turn((x,-61,0),[(.01,2.4),(7,2.24),(8.4,2.91),(10.8,1.8)],METAL,8)
        if not post and i%2 and k<2:
            m.hoop((x+6.1,-61,28),5.65,1.15,Y,METAL,10 if not k else 7,depth=1.27)
    m.section("curved corbels")
    for x in (-147,0,147):
        m.beam((x,.5,-12),(x,-55,-12),7,5,X,BLUE,.76)
        m.beam((x,-2,-12),(x,-2,-36),7,5,X,BLUE,.78)
        if k<2:
            path = [(x,-3-46*(i/n),-34+20*(1-(1-i/n)**2)) for i in range(n+1)]
            m.sweep(path,rect(3.15,3.04),X,METAL)


def gantry_letters(m):
    """Pressed metal returns box. Slot under the rain hood, lower
    inspection door on two knuckles. Fitted to the wall at Y=0.
    """
    m.section("works return")
    # A rolled reveal on three sides and a single fall to the hood.
    m.box((0, -2.71, 0), (16.44, 5.5, 21.2), BLUE, .73)
    m.beam((0, -.45, 12.32), (0, -7.61, 10.14), 18.42, .56, X, PLATE, .13)
    m.box((0, -7.51, 9.72), (18.42, .45, .9), PLATE)
    m.box((0, -.78, 11.34), (16.53, 1.41, 2.26), PLATE)
    m.box((0, -5.66, -2.43), (15.23, .56, 14.52), "well_blue", .21)
    # The intake sits back from the projecting cover.
    m.box((0, -5.67, 6.51), (12.39, .52, 2.32), METAL)
    m.beam((-6.72, -6.28, 7.78), (6.72, -6.28, 7.78), 1.97, .5, Y, PLATE)
    if m.lod == 2:
        return
    m.section("piano hinge")
    for z in (-8.56, 1.91):
        m.round((-7.49, -5.96, z), (-7.49, -5.96, z+1.73), .5, X, PLATE, 7)
    m.round((5.59, -5.89, -2), (5.59, -6.52, -2), 1.05, X, PLATE, 10)
    if not m.lod:
        m.round((5.59, -6.43, -2), (5.59, -6.72, -2), .66, X, METAL, 8)
        m.box((5.57, -6.72, -2), (.19, .13, .97), PLATE)
        for x in (-6.25, 6.25):
            m.round((x, -5.92, -8.37), (x, -6.16, -8.37), .29, X, PLATE, 6)
    # Old tenant card behind rolled zinc. The tenant names have been
    # painted out, leaving the blue civilian collection stripe.
    m.box((-.62, -6.07, 1.91), (9.86, .42, 3.12), PLATE, .12)
    m.box((-.62, -6.29, 1.91), (8.73, .19, 2.18), CASE)
    m.box((-4.11, -6.41, 1.91), (1.52, .12, 2.12), BLUE)


def gantry_hooks(m):
    """Board at the menders' door. A work card, the shears, a spare
    peg for a counterfoil. The card itself is the stock lab clipboard.
    """
    m.section("hooks")
    m.box((0, -.97, -1.37), (43.12, 2, 21.86), PAINT, .41)
    m.box((0, -2.24, 8.55), (44.1, 4.52, 1.86), OAK, .37)
    for x in (-13.5, 0, 13.5):
        m.round((x, -1.86, 5.66), (x, -4.18, 5.66), .37, X, METAL, 7)
        if m.lod < 2:
            m.round((x, -4.09, 5.66), (x, -4.16, 6.7), .39, X, METAL, 7)
    card(m, -13.5, -3.28, 5.66, copy=False)
    # Spring clip over the top of the work sheet. Lift this tongue
    # to find the sketch of the catch in the absence of the day worker.
    if m.lod < 2:
        m.box((-13.5, -3.39, 5.39), (5.38, .61, 1.56), PLATE, .14)
        m.round((-16.62, -3.56, 6.11), (-10.38, -3.56, 6.11), .38, Y, METAL, 7)
    if m.lod == 2:
        return
    m.section("tailor shears")
    # Two handles, offset blades passing at a pin. Scissors hang on
    # the middle peg, below the drip and clear of either paper.
    for side in (-1, 1):
        y = -2.93 + side*.258
        x = 1.59 + 1.85*side
        n = 16 if not m.lod else 9
        ring = [(x+1.76*cos(2*pi*i/n), y, 3.95+1.98*sin(2*pi*i/n))
                for i in range(n)]
        m.sweep(ring,rect(.53,.51),Y,METAL,closed=True)
        m.beam((x, y, 2.06), (1.59, y, .24), .48, .73, Y, METAL, .11)
        m.beam((1.59, y, .24), (1.59-1.41*side, y, -8.49),
               .47, .88, Y, PLATE, .09)
    m.round((1.59, -2.2, .24), (1.59, -3.7, .24), .51, X, METAL, 7)
    if not m.lod:
        for x in (-19.62, 19.62):
            for z in (6.23, -10.11):
                m.round((x, -1.88, z), (x, -2.25, z), .38, X, PLATE, 6)


def gantry_copy(m):
    """A copy hung by the punched edge, with the free corner curling
    forward. Local zero is the hook, not the centre of the paper.
    """
    card(m, 0, 0, 0, copy=True)


def card(m, cx, cy, cz, *, copy):
    m.section("counterfoil" if copy else "shifts")
    n = (9, 5, 2)[m.lod]
    rows = []
    for i in range(n+1):
        t = i/n
        y = .21-.48*sin(pi*t)-1.1*t**5
        z = .75-14.92*t
        rows.append([Vector((cx+x-.52*t, cy+y+d, cz+z+.024*x)) for x,d in
                     ((-4.81,-.063),(-4.81,.063),(4.81,.063),(4.81,-.063))])
    j = len(m.charts)
    m.skin(rows, CASE)
    for i in range(n):
        a,b = .02+.96*i/n,.02+.96*(i+1)/n
        u = .506 if copy else .006
        m.charts[j+4*i+3] = ("menders",[(u+.488,a),(u,a),(u,b),(u+.488,b)])
