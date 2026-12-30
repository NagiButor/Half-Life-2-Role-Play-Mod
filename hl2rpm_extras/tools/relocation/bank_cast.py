"""Street castings on the residential bank.

Units match the 188 HU bay and 137 HU storey in nine.py. The viewer
faces local +Y. The parapets on the newer infill are set back from
the former end pavilions. Only the open side of each bay is dressed.
"""
from math import cos, pi, sin

from mathutils import Vector

from quay_joinery import rect

X,Y,Z = Vector((1,0,0)),Vector((0,1,0)),Vector((0,0,1))
BASE,STUCCO,PAINT,IRON,PATINA,GLASS = ("limewash","pest_render","joinery",
                                      "oxidised","verdigris","pest_glass")


def axis(p):
    return Vector((p[0],p[1],0))


def ribbon(m,path,width,depth,material):
    """Horizontal returns with a continuous upper surface."""
    m.sweep(path,rect(depth,width),Z,material)


def casting(m,outline,steps,material):
    # Each offset is a proportion at one spring line. Keep mortar
    # joints straight around the curved corners and under the drip.
    rings=[[Vector((x*w,y*d,h)) for x,y in outline] for h,w,d in steps]
    m.skin(rings,material)


def bay_light(m,left,right,sill,head,which,arch=0):
    """Tangential paired casements. Preserve a shadow reveal even at LOD2."""
    k=m.lod
    along=(right-left).normalized()
    towards=along.cross(Z)
    origin=(left+right)*.5
    radius=(right-left).length*.5-6.6
    spring=head-arch
    def xyz(x,d,h):
        return origin+x*along+towards*d+Z*h
    def cross(a,b,z,d,w,h,mat):
        m.beam(xyz(a,d,z),xyz(b,d,z),w,h,towards,mat)
    def vertical(x,d,w,t,low,high,mat):
        m.beam(xyz(x,d,low),xyz(x,d,high),w,t,along,mat)
    outline=[(-radius,sill),(radius,sill)]
    if arch:
        n=(14,9,5)[k]
        outline.extend([(radius*cos(pi*i/n),spring+sin(pi*i/n)*arch) for i in range(n+1)])
    else:
        outline.extend([(radius,head),(-radius,head)])
    m.skin([[xyz(x,d,z) for x,z in outline] for d in (.05,.91)],GLASS)
    u0=.046+.49*(which%2)
    v0=.061+.46*((which//2)%2)
    def pane(x,z):
        return (u0+.406*(x/radius*.5+.5),v0+.406*(head-z)/(head-sill))
    m.charts[-1]=(GLASS,[pane(x,z) for x,z in outline])
    cross(-radius-4,radius+4,sill-1.75,2.9,9.7,3.5,BASE)
    top=head if not arch else spring
    for s in (-1,1):
        vertical(s*(radius+1.16),2.32,2.8,5.2,sill,top,PAINT)
    if arch:
        m.sweep([xyz(x,2.39,z) for x,z in outline[2:]],rect(5.1,3.8),towards,PAINT)
    else:
        cross(-radius-3,radius+3,head+1.23,2.37,5.06,3.14,PAINT)
    bar = spring-9.5 if arch else head-22
    cross(-radius,radius,bar,2.18,3.2,2.74,PAINT)
    vertical(0,1.79,2.17,2.49,sill,bar-1.37,PAINT)
    if k==2:
        return
    # The arch over the last floor has radiating bars. Elsewhere one
    # clerestory sash is subdivided into thirds.
    for offset in (-1,1):
        if arch:
            m.beam(xyz(offset*1.2,1.91,bar+1),xyz(radius*.73*offset,1.91,top+arch*.66),
                   1.72,1.43,towards,PAINT)
        else:
            vertical(radius*.407*offset,2,1.31,2.09,bar+1.37,head,PAINT)
    cross(-radius,radius,sill+.6,2,3,1.88,PAINT)
    if k:
        return
    for side in (-1,1):
        vertical(side*(radius+3.18),1.74,1.94,3.53,sill-1,top+1.26,BASE)
    if not arch:
        cross(-radius-5,radius+5,head+3.47,3.24,7.62,2.69,BASE)
        cross(-radius-4,radius+4,sill-4.06,1.74,5.41,1.86,BASE)
    # A lowered blind in selected sashes, cut to the rebate.
    if which%5==1:
        cross(-radius+.11,-1.26,bar-8.6,1.41,.67,14.3,PAINT)


def bank_oriel(m):
    """A shallow bow with three clear faces over a shared springing."""
    k=m.lod
    # The two chords at the sides are 52 HU long. Drainage and balcony
    # posts on the adjacent axes leave at least 14 HU of plain facing.
    outline=[(-74,-9),(-25,-36),(25,-36),(74,-9),(74,4),(-74,4)]
    m.section("three storey oriel")
    casting(m,outline,[(4,1,1),(407,1,1)],STUCCO)
    m.section("coved soffit")
    steps=[(-16,.71,.18),(-12,.75,.29),(-8,.85,.66),(-4,.94,.86),
           (-.8,1.038,1.116),(4.2,1.038,1.116)]
    casting(m,outline,steps if not k else [steps[i] for i in (0,2,4,5)],BASE)
    for j in range(3):
        z=j*137
        m.section("casements "+str(j+1))
        for a in range(3):
            bay_light(m,axis(outline[a]),axis(outline[a+1]),
                      z+(27,30,31)[j],z+(116,113,118)[j],a+3*j,13 if j==2 else 0)
        if k<2:
            edge=[axis(p)+Z*(z+10.6) for p in outline[:4]]
            ribbon(m,edge,5.16,4.8,BASE)
            for i in (1,2):
                p=axis(outline[i])
                m.beam(p+Z*(z+10.32),p+Z*(z+145.74 if j<2 else 405-z),5.25,6,Y,BASE)
        if not k and j:
            for a,b in zip(outline,outline[1:4]):
                centre=(axis(a)+axis(b))*.5
                side=(axis(b)-axis(a)).normalized()
                for shift,height in ((-6,6),(0,10),(6,6)):
                    p=centre+shift*side
                    m.beam(p+Z*(z+14),p+Z*(z+14+height),3.25,3.6,side,BASE)
    m.section("head and flashing")
    casting(m,outline,[(403,1.04,1.091),(409,1.068,1.205),(413,1.068,1.205)],BASE)
    casting(m,outline,[(413,1.08,1.247),(416,1.08,1.247),(424,.96,.31)],PATINA)


def bank_balcony(m):
    """The iron shop bent each railing in one piece and riveted it to
    two C brackets. In plan the rails follow the lip of the casting.
    """
    k=m.lod
    n=(18,12,8)[k]
    def rim(t):
        return Vector((78*cos(t),-8-39*sin(t),0))
    def normal(t):
        return Vector((39*cos(t),-78*sin(t),0)).normalized()
    bow=[rim(i*pi/n) for i in range(n+1)]
    bow.insert(0,Vector((78,6,0)))
    bow.append(Vector((-78,6,0)))
    profile=[(p.x,p.y) for p in bow]
    m.section("stone shoe")
    casting(m,profile,[(0,.94,.88),(4,.985,1),(6,1.04,1.06),(9,1.04,1.06)]
            if k==0 else [(0,.94,.88),(9,1.04,1.06)],BASE)
    def bar(h,d,w):
        ribbon(m,[p+Z*h for p in bow],d,w,IRON)
    m.section("curved handrail")
    bar(49,3.35,2.6)
    bar(13,2.15,2.)
    if not k:
        bar(45,1.09,1.41)
        bar(17,1.16,1.19)
    count=(20,16,10)[k]
    for i in range(count+1):
        t=pi*i/count
        p=rim(t)
        end=i in (0,count)
        weight=2.73 if end else (1.34,1.51,2)[k]
        m.beam(p+Z*9,p+Z*49,weight,weight,normal(t),IRON)
        if not k and i%5==0:
            m.turn(p,[(43,1.16),(46,2.35),(48,1.8),(51,2.17),(53,1.28)],IRON,8)
    if k<2:
        m.section("opposed leaves")
        # Leave the first and last span free for the angled brackets.
        for i in range(2,count-1,2):
            t=pi*i/count
            u=normal(t)
            v=u.cross(Z)
            width=1.72*sin(t)+3.39
            p=rim(t)+Z*31
            # Narrow lozenges sit on the verticals, away from the rails.
            pts=[p+v*(width*cos(a*2*pi/n))+Z*(11.43*sin(a*2*pi/n)) for a in range(n//2)]
            pts.extend([2*p-q for q in pts.copy()])
            m.sweep(pts,rect(1.57,1.39),u,IRON,closed=True)
            if not k:
                m.beam(p-Z*3.6,p+Z*3.6,2.7,2.6,u,IRON,edge=.55)
    for s in (-1,1):
        m.section("balcony console")
        x=s*51
        pts=[(x,3,-20),(x,-6,-18),(x,-17,-12),(x,-23,-5),(x,-29,2)]
        m.sweep(pts if k==0 else pts[::2],rect(5,4),X,IRON)
        if k<2:
            m.box((x,-1,-11),(7.6,5,29),IRON,.75)
            m.box((x,-14,-1.5),(6.4,31,4.6),IRON,.5)
        if not k:
            m.hoop((x,-9,-7.9),4.87,1.64,X,IRON,12,depth=3.33)


def bank_lantern(m):
    """Corner turret over the condemned staircase. The sash chords and
    the rolled seams share the same bearing around the drum.
    """
    k=m.lod
    n=12
    origin=(0,0,0)
    theta=pi/n
    m.section("lower drum")
    m.turn(origin,[(-86,86),(119,86)],STUCCO,n,theta)
    m.turn(origin,[(-76,86),(-69,91),(-60,91),(-56,85)],BASE,n,theta)
    if k<2:
        for i in range(6,12):
            d=Vector((cos(theta+i*2*theta),sin(theta+i*2*theta),0))
            m.beam(86*d-57*Z,86*d+Z*10,6,7,d,BASE)
    m.turn(origin,[(-3,84),(8,90),(13,90),(17,85)],BASE,n,theta)
    m.turn(origin,[(112,85),(122,92),(126,92)],BASE,n,theta)
    m.section("lantern arches")
    corners=[Vector((cos(theta+i*2*theta),sin(theta+i*2*theta),0))*86 for i in range(n)]
    # The five looking back across the ridge are blind. The masonry runs
    # into the hipped roof below the spring line at the sides.
    for i,a in enumerate(corners):
        b=corners[(i+1)%n]
        if (a+b).y>8:
            continue
        bay_light(m,a,b,38,101,i,16)
        if k<2:
            m.beam(a+Z*15,a+Z*120,5.8,5.4,a.normalized(),BASE)
    roof=[(125,93),(131,93),(134,86),(147,83),(167,80),(186,74),(201,65),
          (214,53),(224,38),(232,23),(238,15),(243,11)]
    m.section("bell roof")
    m.turn(origin,roof if not k else [roof[i] for i in (0,1,2,4,6,8,11)],PATINA,
           n*(2 if not k else 1),theta)
    if k<2:
        for a in corners:
            direction=a.normalized()
            # Thin standing seams project from the crown. Follow the
            # same cone stations at the middle distance.
            pts=[direction*(r+.45)+Z*z for z,r in roof[2:]] if not k else [
                 direction*(roof[i][1]+.55)+Z*roof[i][0] for i in (2,4,6,8,11)]
            m.sweep(pts,rect(2.5,1.93),direction.cross(Z),IRON)
        m.turn(origin,[(131,92),(132,92),(134,85)],IRON,24,theta)
    m.section("finial")
    m.turn(origin,[(237,10),(245,12),(247,11),(251,6),(257,10),(264,10),
                   (269,5),(272,3),(298,.91)],PATINA,(16,10,8)[k])


def bank_marquee(m):
    """Barrel glazing and curved console brackets above the house door.
    The centre of the rib is set just below the first balcony slab.
    The bracket seats sit on the portal masonry away from the door.
    """
    k=m.lod
    n=(24,16,8)[k]
    def rib(y):
        def point(t):
            return Vector((90*t,y,146-19*t*t+(.026*(y+84))))
        return [point(i*2/n-1) for i in range(n+1)]
    m.section("wired soffit")
    # Top and bottom follow different arcs on purpose. Each section
    # of the wired sheet is captured under a lead strip.
    m.sweep(rib(-50),rect(86,1.31),Y,"bath_glass")
    m.section("ridge and gutters")
    for y in ([-9,-51,-93] if not k else [-9,-93]):
        m.sweep(rib(y),rect(5.1,5.73),Y,IRON)
    for i,p in enumerate(rib(-92)[::n//8]):
        if i in (0,8):
            m.beam(p-Y*3,p+Y*95+2.46*Z,5.97,7.2,X,PATINA)
        elif not (k==2 and i%2):
            m.beam(p,p+Y*84+2.18*Z,2.02,2.69,X,IRON)
    m.section("front arch")
    lip=rib(-93)
    m.sweep([p-Z*(4.6+6.75*(abs(p.x)/90)**2) for p in lip],rect(3.96,2.7),Y,IRON)
    if k==0:
        for i,p in enumerate(lip[1:-1]):
            m.beam(p-Z*1.8,p-Z*(5+6.79*(abs(p.x)/90)**2),1.88,1.73,X,IRON)
    for s in (-1,1):
        m.section("stone mounting")
        x=s*76
        m.box((x,-27,105),(11,5,49),IRON,1.4)
        m.beam((x,-28,125),(x,-94,123),6.48,5.1,X,IRON,.81)
        # Brackets reach under the edge of the front arch but never
        # below head height on the stair threshold.
        pts=[(x,-26,86),(x,-33,95),(x,-40,103),(x,-51,112),
             (x,-64,118),(x,-76,121),(x,-91,122)]
        m.sweep(pts[::2 if k else 1],rect(4.6,5.1),X,IRON)
        if k<2:
            m.hoop((x,-41,115),8,1.91,X,IRON,16 if not k else 10,depth=3.8)
            m.hoop((x,-55,119),3.62,1.67,X,IRON,12 if not k else 8,depth=3.2)
        if not k:
            for z in (88,119):
                m.round((x,-28,z),(x,-31.3,z),1.94,X,IRON,6)
            m.turn((89*s,-93,108),[(0,1.87),(5,3.84),(8,3.84),(11,2.2),(17,2.2)],
                   PATINA,10)


def bank_grille(m):
    """Small bowed flower guard let into the stone cheeks of a light.
    Open iron bars keep the drain visible from the street.
    """
    k=m.lod
    path=[(-29,1),(-29,-8),(-27,-13),(-22,-16),(22,-16),(27,-13),(29,-8),(29,1)]
    if k==2:
        path=[(-29,1),(-29,-14),(29,-14),(29,1)]
    m.section("guard basket")
    for z,d,w in ((1,1.83,1.8),(19,2.03,1.82)):
        ribbon(m,[axis(p)+Z*z for p in path],d,w,IRON)
    count=(12,10,6)[k]
    for j in range(count+1):
        x=(j*2/count-1)*25.5
        y=(-16 if j not in (0,count) else -13.8) if k<2 else -14
        m.beam((x,y,1),(x,y,19),1.22,1.18,X,IRON)
        if k==0 and j%3==0:
            m.turn((x,y,0),[(11,1.04),(13,1.57),(14,.85),(17,.74)],IRON,6)
        if k<2 and not j%2:
            m.beam((x,y,1.03),(x,1,1.03),1.27,1.37,X,IRON)
    for s in (-1,1):
        x=29*s
        m.beam((x,-4,.14),(x,-4,20.15),2.18,2.12,Y,IRON)
        if not k:
            m.box((x,-.1,19),(3.6,2.9,5.13),IRON,.71)
            m.box((x,-.1,1),(3.6,2.9,5.13),IRON,.71)


def bank_casement(m):
    """Two full-height French leaves between fixed side lights. The
    closed pair lines up with the centre of a projecting balcony.
    """
    k=m.lod
    m.section("balcony door")
    for i,(x0,x1,h) in enumerate(((-85,-36,32),(-36,36,12),(36,85,32))):
        bay_light(m,axis((x0,-.32)),axis((x1,-.32)),h,121 if i==1 else 111,
                  i+4,19 if i==1 else 0)
    m.section("lower panels")
    for s in (-1,1):
        x=s*15.45
        m.box((x,-1.65,25),(28.5,1.45,25),PAINT)
        m.box((x,-2.84,25),(22,1.18,18),BASE)
        if k<2:
            m.box((x,-3.61,25),(18,.95,14.7),PAINT)
        if not k:
            m.box((s*2.69,-4.2,53),(2.71,1.48,8.5),IRON,.5)
            m.round((s*2.69,-4.35,54),(s*2.69,-7.4,54),.52,X,IRON,6)
            m.round((s*2.69,-7.34,54),(s*8,-7.34,54),.67,Y,IRON,6)


def bank_shoe(m):
    """Outlet elbow below the rolled 128/256 HU pipe sections. The
    shoe turns out and stops above the footpath, below the first sill.
    """
    k=m.lod
    m.section("cast shoe")
    centre=Vector((0,-4.25,0))
    m.turn(centre,[(0,4.22),(87,4.22)],IRON,(12,9,6)[k])
    m.turn(centre,[(86,4.51),(89,5.72),(94,5.72),(96,4.45)],IRON,(12,9,6)[k])
    if k<2:
        for h in (7,75):
            m.turn(centre,[(h-2,4.18),(h,5.37),(h+2,5.37),(h+3,4.19)],IRON,10 if not k else 8)
            m.box((0,1.7,h),(6.2,4.8,4.8),IRON,.42)
