"""Cast and pressed fittings of the disused railway telephone exchange.

The building's street face is at Y=0. The operator's benches are behind
the tall lights. Spacing on the glazing follows the rows of the benches,
not the floor divisions of the tenement next door.
"""
from math import cos, pi, sin

from mathutils import Vector

from station_iron import EDGE, IRON, PLINTH, STONE, WOOD, X, Y, Z, ZINC, circle, clip_rect

BRASS = "ferrule"
CHINA = "porcelain"
COPPER = "verdigris"
GLASS = "pest_glass"
WIRE = "north_light"
PUTTY = "limewash"


def plate(m, centre, width, base, spring, rise, y, material, sector):
    # Draw the hopper head as part of the pane, without the stray
    # rectangular corners a full-size backplate would leave in the reveal.
    n = (12, 8, 5)[m.lod]
    curve = [(width*cos(pi*i/n), spring+rise*sin(pi*i/n)) for i in range(n+1)]
    rim = [(-width,base),(width,base),*curve]
    m.skin([[Vector((centre+x,d,z)) for x,z in rim] for d in (y+1.3,y)],material)
    u,v = (.039+.478*(sector%2),.04+.474*((sector//2)%2))
    m.charts[-1] = (material, [(u+.426*(x+width)/(width*2),
                                v+.412*(spring+rise-z)/(spring+rise-base)) for x,z in rim])
    return curve


def switch_lights(m):
    """Pair a cable-floor light with a deeper, double-height switchroom sash."""
    q=m.lod
    for i,(sill,spring,rise) in enumerate(((172,267,10),(338,453,30))):
        m.section(("cable floor","switchroom")[i])
        arc=plate(m,0,37,sill,spring,rise,13,GLASS if not i else WIRE,2*i)
        path=[(-37,sill),(37,sill),*arc]
        m.sweep([(x,9.8,z) for x,z in path],clip_rect(5.8,4.5,.53 if not q else 0),
                Y,IRON,closed=True)
        # A cast hood over the brick arch. Its end blocks bear on the
        # piers, outside the glazed opening, rather than on the transom.
        cap=[(x*1.112,-1,z+4.) for x,z in arc]
        m.sweep(cap,clip_rect(13.,9.,1.1 if not q else 0),Y,STONE)
        m.box((0,-2,spring+rise+4.1),(11,16,16),PUTTY,.7)
        for s in (-1,1):
            m.box((s*41,-1,spring+1.),(10.,14.,11.),STONE)
            m.box((s*40,8,(sill+spring)/2),(3.,14.,spring-sill),PLINTH)
        m.box((0,2,sill-3.3),(92,28,7),STONE,.8)
        if q<2:
            m.box((0,-5,sill-8.7),(78,10,4),PLINTH)
            for s in (-1,1):
                m.box((s*31,-4,sill-13.3),(9,8,6),STONE,.66)
        y=9.6
        m.beam((-35,y,spring-8),(35,y,spring-8),5.3,4.1,Y,IRON)
        for x in (-12.5,12.5):
            m.beam((x,y,sill+1.75),(x,y,spring-10),4.7,2.5,Y,IRON)
        if q<2:
            mid=sill+(spring-8-sill)/2
            for z in (mid,) if q else (sill+(mid-sill)/2,mid,mid+(mid-sill)/2):
                m.beam((-35,10.4,z),(35,10.4,z),2.8,1.8 if z==mid else 1.1,Y,IRON)
            if i:
                for x in (-28,-18,0,18,28):
                    m.beam((0,10.7,spring-6),(x,10.7,spring+rise*(1-(x/37)**2)**.5-1),
                           2.82,1.5,Y,IRON)
            else:
                for x in (-12.5,12.5):
                    m.box((x,10.55,spring-.5),(1.9,3.,12.7),IRON)
        else:
            m.box((0,11.,(spring+sill-8)/2),(70.,2.,1.8),IRON)


def switch_steps(m):
    """Long paired landings cut across both street faces of the stair well."""
    q=m.lod
    m.section("stair landings")
    for i,x in enumerate((-23,23)):
        plate(m,x,18,0,100,18,12.,WIRE,i+1)
        rim=[(x-18,0),(x+18,0)]+[(x+18*cos(pi*j/8),100+18*sin(pi*j/8)) for j in range(9)]
        m.sweep([(a,9.,b) for a,b in rim],clip_rect(6,4),Y,EDGE,closed=True)
        m.box((x,9.9,49),(2,3.8,95),IRON)
        for z in ((27,55,82,99) if not q else (55,99)):
            m.box((x,10.,z),(33.,4.2,2.8),IRON)
    m.box((0,3.5,50),(5.8,20,101),STONE)
    m.box((0,-2.,-4),(111,27,8),STONE,.9)
    for s in (-1,1):
        m.box((s*44,4,49.),(5.,18.,99.),PLINTH)
        m.box((s*44,0,99.),(12,24,6.),STONE)
        n=(12,9,5)[q]
        m.sweep([(23*s+21*cos(pi*i/n),-2.,100+21*sin(pi*i/n)) for i in range(n+1)],
                clip_rect(17.,5.9),Y,STONE)
    if q<2:
        # The flared head supports both arches.
        m.turn((0,-4.,94.),[(0,3.1),(4,3.1),(7,6.3),(9,6.3)],STONE,n=8)
        m.box((0,-7,33.),(6,5,47),PUTTY)
        for s in (-1,1):
            m.box((s*40,-4.,-11.),(10,13,8),PLINTH,.6)


def switch_dial(m):
    """A cast bell in a circular panel over the old public call booths."""
    m.section("bell relief")
    q=m.lod
    n=(28,18,12)[q]
    m.turn((0,0,0),[(0,35),(4,35),(7,32),(8,26)],STONE,n,axes=(X,Z,-Y))
    m.turn((0,-7.8,0),[(0,25.4),(1.4,25.4)],IRON,n,axes=(X,Z,-Y))
    m.hoop((0,-8.9,0),27.6,2.9,Y,COPPER,n,depth=3.)
    # Silhouette of the old bell without any printed station branding.
    m.turn((0,-9.,0),[(-11,16),(-9,16),(-5,12),(6,10),(11,7),(13,3)],STONE,
           (14,10,7)[q])
    m.turn((0,-12.,-16.),[(0,1.4),(2,3.),(4.6,2.5)],STONE,n=8)
    m.turn((0,-10.,12.),[(0,2.),(4,2.5),(6,1.4)],STONE,n=7)
    if q<2:
        for s in (-1,1):
            for z in (-5.,1.,7.):
                m.beam((s*13,-10,z),(s*19,-10,z+.40*z),2.1,1.7,Y,PUTTY)
        for j in range(8):
            a,b=31.4*cos(j*pi/4),31.4*sin(j*pi/4)
            m.turn((a,-6,b),[(0,1.18),(1.9,.9)],PLINTH,n=6,axes=(X,Z,-Y))


def switch_crown(m):
    """An octagonal zinc cap and the earthed service finial.

    This is not a church spire. The flat on the copper lantern carries
    the porcelain feed-through and the cable yoke. A stair from the
    landings below reaches the louvres.
    """
    q=m.lod
    plan=[(-.68,-1.),(.68,-1.),(1.,-.68),(1.,.68),(.68,1.),(-.68,1.),(-1.,.68),(-1.,-.68)]
    def ring(radius,h):
        return [Vector((radius*x,radius*y,h)) for x,y in plan]
    def spun(rings,mat):
        m.skin([ring(r,h) for r,h in rings],mat)
    m.section("leaded coping")
    spun([(89,0),(100,6),(103,8),(104,14),(101,17)],STONE)
    skirt=[(107,17),(98,24),(85,44),(64,110),(54,124),(47,130)]
    spun(skirt,COPPER)
    for j,(x,y) in enumerate(plan):
        ref=Vector((-y,x,0)).normalized()
        if q<2:
            m.sweep([(x*r,y*r,h) for r,h in skirt],clip_rect(3,4),ref,ZINC)
        if not q:
            u,v=plan[(j+1)%8]
            pts=[(x*.5+u*.5,y*.5+v*.5)]
            if not j%2:
                pts.extend(((x*.8+u*.2,y*.8+v*.2),(x*.2+u*.8,y*.2+v*.8)))
            for a,b in pts:
                m.sweep([(a*r,b*r,h) for r,h in skirt[1:-1]],clip_rect(1.9,1.9),
                        Vector((-b,a,0.)).normalized(),COPPER)
    m.section("extractor and porcelain entry")
    spun([(47,130),(53,133),(53,138)],ZINC)
    spun([(43,138),(43,171)],IRON)
    if q<2:
        for z in range(142,170,6 if not q else 10):
            spun([(46,z),(43,z+3)],COPPER)
        for x,y in plan:
            m.round((43*x,43*y,137),(43*x,43*y,171),2.7,Y,ZINC)
    spun([(53,171),(55,174),(38,182),(15,195),(10,204)],COPPER)
    m.turn((0,0,204),[(0,10),(6,8),(8,12),(10,12),(14,5),(35,4)],ZINC,n=8)
    m.round((0,0,238),(0,0,299),2.,Y,IRON,n=6)
    for z,w in ((239,51),(268,37)):
        m.box((0,0,z),(2*w+5,5,4),IRON)
        for s in (-1,1):
            m.beam((0,0,z-16),(s*(w-6),0,z-2),2.7,3.,Y,IRON)
            for d in (w,w-17):
                prof=[(0,4),(3,4),(4,2.5),(6,3.7),(9,2.1),(12,2.1)]
                m.turn((s*d,0,z+2),prof if q<2 else [(0,4),(12,3)],CHINA,n=8 if not q else 5)


def switch_shelter(m):
    """Copper hood over the alcove with iron spandrels, drain and patch lead."""
    q=m.lod
    m.section("street telephone awning")
    # The leading edge projects 42 HU beyond the piers. End frames
    # take the load. The centre tie carries the glass weather strip.
    def span(rim,a,b,mat):
        m.skin([[Vector((x,y,z)) for y,z in rim] for x in (a,b)],mat)
    span([(0,9),(-77,0),(-77,3),(0,12)],-96,96,COPPER)
    span([(-81,3),(-81,-3),(-79,-5),(-73,-5),(-71,-3),(-71,3)],-98,98,ZINC)
    for x in (-86.,0.,86.):
        m.beam((x,1,7.3),(x,-76,-1.9),3.2,4.,X,IRON)
        m.beam((x,1,13),(x,-76,4.),1.5,2.,X,COPPER)
        if x:
            m.box((x,-31,-12),(8.,3.,37.),IRON,.84)
            arc=[(x,-67+35*cos(i*pi/18),-33+31*sin(i*pi/18)) for i in range(10)]
            m.sweep(arc,clip_rect(3.5,3.5),X,IRON)
            if q<2:
                m.hoop((x,-42,-9),6.,2.,X,IRON,12,depth=4)
    if q==2:
        return
    m.section("cloth wrapped drop and clips")
    for side in (-1,1):
        x=side*35
        m.sweep([(x,4,-36),(x,.3,-28),(x,.3,-12),(x+side*3,.3,-8),
                 (x+side*14,.3,-8),(x+side*18,.3,-4),(x+side*18,.3,5)],
                circle(.94,6),Y,IRON)
        m.box((x,.65,-19.),(4.,2.8,1.9),ZINC)
        if not q:
            for z in (-19.,-29.):
                m.turn((x+3,0,z),[(0,1.6),(1.1,1.6),(1.5,.72)],BRASS,6,axes=(X,Z,-Y))

    # The chair of the test switch is at (-6.9,57) in the wall elevation.
    # Seat the lugs on the timber board. The EP2 switch itself is dynamic.
    m.section("test pair and porcelain stand-offs")
    m.box((0, 2.05, -54), (20, 2.1, 23), IRON, .65)
    m.box((0, 1.10, -54), (11, .42, 19), ZINC, .19)
    for sign in (-1,1):
        x=sign*7.5
        for z in (-61.,-47.):
            m.turn((x,1,z),[(0,1.84),(.81,1.84),(1.24,1.21),(2.,1.37),(2.52,1.)],
                   CHINA,8 if not q else 5,axes=(X,Z,-Y))
            if not q:
                m.turn((x,-1.51,z),[(0,.7),(.7,.7),(.95,.42)],BRASS,6,axes=(X,Z,-Y))
        a=sign*16
        m.sweep([(x,-1.06,-47),(a,-1.06,-47),(a+sign*2,-.52,-45),
                 (a+sign*2,.65,-33),(a+sign*3,.65,-31),(sign*35,.65,-31)],
                circle(.69,6 if not q else 4),Y,IRON)
        m.box((sign*18,.91,-39),(3.6,4.04,1.41),ZINC,.32)
    # A cut loop from the absent receiver hangs to the left. The
    # matching leg still reaches the terminal of the working instrument.
    m.sweep([(-7.5,-1.08,-61),(-13,-.65,-61),(-16,-.33,-64),
             (-16,.52,-72),(-18,.52,-74),(-21,.52,-74),(-24,1,-71)],
            circle(.65,6 if not q else 4),Y,IRON)
    m.sweep([(7.5,-1.08,-61),(16,-.65,-61),(18,.34,-59),(18,1,-54),
             (20,1,-52),(28,1,-52)],circle(.65,6 if not q else 4),Y,IRON)


def switch_grille(m):
    """Raised steel grilles protect the former accumulator room."""
    q=m.lod
    m.section("frosted basement light")
    plate(m,0,45,0,65,8,13,WIRE,3)
    m.box((0,9,30),(4,4,63),IRON)
    m.box((0,9,43),(88.,4.,3.),IRON)
    m.box((0,4,-4),(109.,26.,8.),PLINTH,.75)
    rim=[(-45.,0),(45.,0)]+[(45*cos(pi*i/9),65+8*sin(pi*i/9)) for i in range(10)]
    m.sweep([(x,7,z) for x,z in rim],clip_rect(7.,5.),Y,IRON,closed=True)
    m.sweep([(x*1.08,-1,z+5.) for x,z in rim[2:]],clip_rect(12.,10.),Y,STONE)
    for z in (8,54):
        m.box((0,-5,z),(109.,3.,4.),IRON)
    for j in range(-4,5,2 if q==2 else 1):
        x=10*j
        m.round((x,-5,0),(x,-5,65-abs(j)),1.45,Y,EDGE,n=7)
        if not q:
            m.turn((x,-5,54),[(0,2.7),(4,2.7),(5,1.45)],IRON,n=6)
