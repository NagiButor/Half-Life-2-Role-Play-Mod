"""Furniture improvised by the two shifts at Stair C.

Axes and lengths match the first floor of landing.py. Material charts
are cut from the mounted citizen jacket, bed ticking and upholstery.
The bed opens towards +Y. The drying frame folds against an X wall.
"""
from math import cos, pi, sin

from mathutils import Vector

X,Y,Z = Vector((1,0,0)),Vector((0,1,0)),Vector((0,0,1))
PIPE,PLANK,LINEN,CHECK,WOOL = "oxidised","walnut","ticking","homespun","workcoat"


def wheel(n):
    return [(cos(2*pi*i/n),sin(2*pi*i/n)) for i in range(n)]


def section(m,path,r,axis,mat=PIPE,sides=8):
    n = (sides,6,4)[m.lod]
    m.sweep(path,[(r*x,r*y) for x,y in wheel(n)],axis,mat)


def drying_cot(m):
    """Foldaway, turned at the foot. A 78 by 34 sleeping surface."""
    k = m.lod
    if k==3:
        m.box((0,0,9.55),(79,35,19.1))
        return
    m.section("tubular sides and X legs")
    for side in (-1,1):
        y = side*16.9
        m.round((-39.9,y,15.4),(39.9,y,15.4),.86)
        for x in (-27,27):
            # The lower shoe points into the triangle so that both
            # touching points are inside the fabric at the head end.
            m.round((x+side*7.9,y,.38),(x-side*7.9,y,15.4),.73)
            m.round((x-side*7.9,y-1.54*side,.38),(x+side*7.9,y-1.54*side,15.4),.73)
            if k==0:
                m.round((x,y-.26*side,7.9),(x,y+1.12*side,7.9),1.19,X,"zinc",12)
                for d in (-1,1):
                    m.box((x+side*7.9*d,y+(.77*d-.77)*side,.46),(3,2,.92),PIPE,.36)
    for x in (-39.2,39.2):
        m.round((x,-16.9,15.4),(x,16.9,15.4),.68,X)

    def ticking(a,b,w,z,h,tuft):
        n=(20,12,8)[k]
        spans=(13,8,4)[k]
        rings=[]
        for j in range(spans+1):
            t=j/spans
            taper = (.74 if tuft else .92) if j in (0,spans) else 1.
            hoop=[]
            for u,v in wheel(n):
                def rounded(f):
                    return abs(f)**.43*(1 if f>=0 else -1)
                y=w*rounded(u)*taper
                height=h*rounded(v)*taper
                dent = (1.45 if tuft else .41)*sin(pi*t)**2*cos(y*.116)**2
                seam = .24*sin(y*.74+j)*sin(pi*t)
                hoop.append(Vector((a+(b-a)*t,y,z+height+seam-dent*max(0,v))))
            rings.append(hoop)
        m.skin(rings,LINEN)

    m.section("stuffed ticking")
    ticking(-39,39,16.18,17.24,1.91,False)
    ticking(-38,-22,11.67,21.12,3.16,True)

    # Double the wool back over the upper edge. The lower hem hangs
    # down the aisle side at a different depth at each cut.
    m.section("checked counterpane")
    divisions = (23,12,5)[k]
    width = (13,7,3)[k]
    rings=[]
    for j in range(divisions+1):
        t = j/divisions
        x = -17.3+55.8*t
        roll = 1.48*max(0,1-7*t)
        loose = 1.38+.71*sin(9*t)+.35*cos(19*t)
        top=[]
        for i in range(width+1):
            r=i/width
            y = -15.8+31.4*r
            fold = .44*sin(x*.85-y*.31)+.51*cos(.56*y+.36*x)
            edge = .73*sin(y*.35)*sin(pi*t*2)*(1-r)
            top.append(Vector((x+edge,y,21.15+roll+loose*.37+fold)))
        top.append(Vector((x,17.85,20.17+.23*loose)))
        top.append(Vector((x,18.56+.31*loose,17.43)))
        if k<2:
            top.append(Vector((x,19.77+.55*sin(33*t),14.13)))
        top.append(Vector((x,19.83+sin(38*t),9.3+1.25*loose+2.11*cos(11*t))))
        # Make a closed hem by offsetting along the local section
        # normal. Each section lies in its own vertical cutting plane.
        inner=[]
        for i,p in enumerate(top):
            guide=top[min(i+1,len(top)-1)]-top[max(0,i-1)]
            inner.append(p-X.cross(guide).normalized()*.74)
        rings.append(inner+top[::-1])
    m.skin(rings,CHECK)

def drying_jacket(m):
    """An empty blue work jacket left on the hook. Wall at Y = 0."""
    k=m.lod
    m.section("coat peg")
    m.box((0,-.72,0),(6,1.44,8),PLANK,.48)
    section(m,[(0,-1.34,-1.4),(0,-4.16,-.76),(0,-5.64,1.22),
               (0,-5.48,2.72)],.46,X)
    m.section("shared jacket")
    n=(24,16,10)[k]
    # Worn with the same small chest tag as the other residents.
    # Keep the placket at -Y, separate the two sleeves from the shirt
    # front on the original sheet. The seam is on the inside of the arm.
    def cut(points,sleeve=False):
        rings=[]
        arcs=wheel(n)
        for z,x,y,w,d in points:
            hoop=[]
            for i,(p,q) in enumerate(arcs):
                fall=max(0,min(1,-z/20))
                flap=.28*sin(10*pi*i/n+z*.14)*fall
                bottom=min(0,z+25)
                hem = 0 if z in (points[0][0],points[-1][0]) else bottom*.15*sin(p*3.6)+flap*.3
                hoop.append(Vector((x+w*p,y+(d+flap)*q+sin(z*.18)*.29,z+hem)))
            rings.append(hoop)
        base=len(m.charts)
        m.skin(rings,WOOL)
        for j in range(len(points)-1):
            for i in range(n):
                def chart(a,b):
                    u=cos(a*2*pi/n)
                    t=(points[b][0]-points[0][0])/(points[-1][0]-points[0][0])
                    if sleeve:
                        return (.077+.039*u,.52-.23*t)
                    if i<n//2:
                        return (.75+.203*u,.401-.32*t)
                    return (.245+.12*u,.552-.242*t)
                m.charts[base+j*n+i]=(WOOL,[chart(i,j),chart(i+1,j),chart(i+1,j+1),chart(i,j+1)])
    torso=[(-31,.5,-4.16,8.75,2.59),(-29.7,.45,-4.08,8.52,2.41),
           (-22.6,-.76,-3.91,7.84,1.86),(-16,.06,-4.49,7.53,1.99),
           (-12,.16,-4.26,8.15,2.26),(-7,0,-4.12,8.35,2.48),
           (-5,0,-4.07,7.62,2.26),(-2.6,0,-4.39,4.15,1.82),
           (-1.37,0,-4.31,1.56,1.16)]
    cut(torso if k<2 else [torso[i] for i in (0,3,5,8)])
    for s in (-1,1):
        sleeve=[(-29.1+1.54*s,s*9.45-1.36,-6.84,1.62,1.19),
                (-27.72+1.49*s,s*9.61-1.09,-6.68,1.67,1.34),
                (-26.57+1.19*s,s*9.77-.64,-6.51,1.99,1.66),(-21.9,s*9.92,-5.52,1.85,1.64),
                (-19.7,s*10.26,-4.91,1.94,1.69),(-18.3,s*10.32,-4.45,1.87,1.43),
                (-11,s*9.75,-4.22,1.83,1.98),(-7,s*8.91,-4.36,2.17,2.26),
                (-5.63,s*8.62,-4.45,1.94,1.95),(-4.2,s*6.79,-4.22,.97,1.45)]
        cut(sleeve if not k else [sleeve[i] for i in (0,4,7,9)],True)
        if k!=2:
            # Turned collar.
            m.sweep([(s*1.36,-4.76,-1.27),(s*3.51,-6.05,-2.88),
                     (s*2.46,-6.61,-6.18)],[(-.28,-1.24),(.28,-1.24),(.28,1.24),(-.28,1.24)],Y,WOOL)
    if not k:
        m.round((0,-4.31,-2.44),(0,-4.59,.24),.28,X,PIPE)

def drying_return(m):
    """Same pulleys after the porter brings the linen in."""
    m.section("bare cord")
    k = m.lod
    n = (28,18,10)[k]
    section(m,[(536*i/n,0,-4*10*i*(n-i)/n**2) for i in range(n+1)],.55,Y,sides=7)


def drying_airer(m):
    """A hinged pair of drying wings. Inboard rail sits 68 HU up."""
    k=m.lod
    m.section("folding side brackets")
    for s in (-1,1):
        x=s*24
        m.box((x,-.82,0),(3,1.64,26),PLANK,.48)
        m.round((x,-1,-10),(x,-14,8.44),.66,X)
        section(m,[(x,-1,9),(x,-14.2,9),(x,-15.8,8.8),(x,-17,7.51),
                   (x,-17,5),(x,-15,4.3)],.84,X)
        if not k:
            for h,y in ((-10,-1.5),(9,-1.56),(8.6,-14)):
                m.round((x-2.18,y,h),(x+2.18,y,h),1.09,Y,"zinc",12)
    for y in (-4.8,-10,-15):
        m.round((-24,y,9),(24,y,9),.68,Y,PLANK)
    if k==0:
        for s in (-1,1):
            m.round((s*24,-1.45,-9),(s*19,-7,8),.29,X)


def drying_towels(m):
    """Drape clean and used linen over different rungs."""
    m.section("airing")
    k = m.lod
    n = (17,10,5)[k]
    for mid,half,y,fall,dye in ((-13.65,7.81,-10,32,LINEN),(8.19,12.83,-15,42,CHECK)):
        rings=[]
        for i in range(n+1):
            t=i/n
            x=mid+(2*t-1)*half
            # Run anticlockwise around the exposed end of each towel.
            drop=9-fall+cos(7*t)*1.63+sin(10*t)*.38
            front=y-1+.87*sin(22*t)+.34*sin(11*t)
            back=y+1.29+.55*sin(27*t+.25)
            profile=[(front,drop),(front-.32,drop+1.02),(y-1.3+.36*sin(26*t),-5),
                     (y-1.23,8.95),(y-.96,9.88),(y,10.26),(y+.94,9.97),
                     (y+1.29,9.16),(back,drop+9.5),(back-.46,drop+9.47),
                     (y+.87,9.06),(y+.67,9.54),(y,9.84),(y-.67,9.48),
                     (y-.82,8.94),(y-.83+.36*sin(26*t),-5),(front+.13,drop+1.16),(front+.42,drop+.04)]
            if k:
                profile=[profile[j] for j in (0,3,5,7,8,9,10,12,14,17)]
            rings.append([Vector((x,u,h)) for u,h in profile[::-1]])
        m.skin(rings,dye)


def drying_supply(m):
    """Three basin branches and an isolated former hot riser.

    Centre at the middle basin. Inlet on the entry side of the room.
    Keep the existing mixer on the porcelain, including its handles.
    """
    k=m.lod
    m.section("riser and old stop")
    r=2.07
    for x in (133,146):
        m.round((x,-6,0),(x,-6,140),r)
        for z in (6,63,118):
            m.round((x,-6,z-1.36),(x,-6,z+1.36),2.65,Y,"zinc")
            if k!=2:
                m.box((x,-1.91,z),(3.67,4,2.31),PIPE)
    m.round((133,-6,53),(133,-13,53),1.39,X)
    m.hoop((133,-12.75,53),4.9,1.06,Y,"tin",(20,12,7)[k],depth=1.3)
    for dx,dz in ((4.76,0),(0,4.76)):
        m.round((133-dx,-12.7,53-dz),(133+dx,-12.7,53+dz),.46,Y,"tin")
    m.section("galvanised distribution")
    section(m,[(133,-6,92),(-102,-6,92),(-106,-6,91.28),
               (-109.2,-6,88.68),(-110,-6,84),(-110,-6,0)],1.43,Y)
    # Terminate below the bowls. The stock taps stand 44.6 HU above
    # the floor with their spouts extending back into the aisle.
    for x in (-71,18,107):
        m.round((x-2,-6,92),(x+2,-6,92),1.95)
        section(m,[(x,-6,92),(x,-6,28.4),(x-.52,-6,26.63),
                   (x-2.15,-6,25.39),(x-3.7,-6,25),(x-17,-6,25)],.86,Y)
        if k!=2:
            for z in (49,78,88):
                m.round((x,-6,z-1),(x,-6,z+1),1.28,Y,"zinc")
            m.round((x,0,78),(x,-6,78),.91,X)
            m.round((x,0,78),(x,-1.3,78),2.83,X)
            m.round((x,-6,62),(x,-9,62),1.31,X,"zinc")
            m.round((x-2.2,-9,62),(x+2.2,-9,62),.49,Y)
