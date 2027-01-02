"""Joinery for the north-facing daylight studio by the inspection lane.

On the drawing, X increases to the right of the photographer's door.
The wall is Y=0. The observer stands in negative Y. The four storeys have
different lighting requirements. Don't stack the same six casements.
"""
from math import cos, pi, sin

from mathutils import Vector

from bank_cast import bay_light
from station_iron import IRON, STONE, X, Y, clip_rect, curve

COPPER = "verdigris"
SASH = "linden"
GLASS = "pest_glass"
PLATE = "north_light"
WOOD = "walnut"


def frame(m, x, y, z, reach, rise, breadth, depth, material):
    """Half round around an opening, with flat end bearings."""
    n = (18,12,6)[m.lod]
    m.sweep([(x+reach*cos(i*pi/n), y, z+rise*sin(i*pi/n)) for i in range(n+1)],
            clip_rect(depth,breadth,.64 if not m.lod else 0),Y,material)


def studio_sashes(m):
    """Three tall iron sashes on a shallow oriel.

    The oriel backs onto the wall and projects in front of both
    end pilasters. The sheet just behind it is interrupted by alternating
    strips of blind. The third light still receives the full sky.
    """
    q = m.lod
    m.section("oriel floor and crown")
    # Fold the leading edge back onto the side wall, rather than
    # allowing the end faces of a beam to poke through the trim.
    outline = [(-176.,0.),(-176.,-20.),(-166.,-35.),(166.,-35.),
               (176.,-20.),(176.,0.)]
    def course(steps,mat):
        m.skin([[Vector((x*size,y*run+1,z)) for x,y in outline] for z,size,run in steps],mat)
    course([(0,1,.84),(6,1.015,1.02),(12,1.,1)], STONE)
    course([(12,.996,.936),(35,.996,.936),(39,1.,1.014)],COPPER)
    course([(168,.99,.91),(172,1.,1.04),(178,1.018,1.1),(181,1.018,1.1)],IRON)
    course([(181,1.033,1.19),(185,1.033,1.19),(193,1.,.26)],COPPER)
    for s in (-1.,1.):
        m.box((s*168.,-10.,104.),(15.,21.,132.),IRON)
        m.beam((s*172.,-18.,103.5),(s*164.,-30.,103.5),10.,130.,Vector((12.*s,-8.,0.)),SASH)
    m.section("daylight sashes")
    # A round at each top corner rather than a half-circle. The wide
    # clear middle of the plate was important for the old glass process.
    n = (7,4,2)[q]
    for j,x in enumerate((-108.,0.,108.)):
        arc = [(32.+17.*cos(i*pi/(2*n)),145.+17.*sin(i*pi/(2*n))) for i in range(n+1)]
        rim = [(-49.,39.),(49.,39.),*arc,*[(-a,b) for a,b in reversed(arc)]]
        m.skin([[Vector((x+a,y,z)) for a,z in rim] for y in (-25.,-27.)],PLATE)
        # Cut each plate out of one quarter of the stock dusty glass.
        u,v = (.044+.487*(j%2),.048+.475*(j//2))
        m.charts[-1] = (PLATE, [(u+.41*(a+49.)/98.,v+.407*(162.-z)/123.) for a,z in rim])
        m.sweep([(x+a,-29.,z) for a,z in rim],clip_rect(5.6,4.9,.56 if not q else 0),
                Y,SASH,closed=True)
        if j!=2:
            m.box((x,-27.56,155.-j*8.),(94.,.8,13.+16.*j),"ticking")
            m.beam((x-46.,-28.,148.-j*16.),(x+46.,-28.,148.-j*16.),1.8,2.2,Y,IRON)
        if q<2:
            for z in (17.,31.):
                m.beam((x-47.,-32.1,z),(x+47.,-32.1,z),2.23,1.9,Y,SASH)
            for a in (-46.,46.):
                m.box((x+a,-32.5,24.),(2.16,2.2,13.),SASH)
        if q==0:
            for s in (-1.,1.):
                a=x+s*39.
                m.sweep(curve([(a,-33.,24.),(x+s*28.,-33.,33.),
                               (x+s*17.,-33.,14.),(x+s*7.,-33.,24.)],12),
                        clip_rect(1.43,1.61),Y,IRON)
            m.hoop((x,-33.,24.),5.,2.1,Y,IRON,14,depth=2.)

    m.section("bearing shoes")
    for x in (-162.,-54.,54.,162.):
        m.box((x,-12.6,100.),(8.7,27.,137.),IRON)
        m.box((x,-29.,91.),(10.,8.,153.),SASH,.81)
        if q<2:
            m.round((x,-33.,39.),(x,-33.,164.),2.14,X,COPPER)
            m.box((x,-34.,164.),(13.,8.,9.),IRON,1.)
            m.box((x,-34.,36.),(15.,7.,5.),IRON,.61)
        m.beam((x,-1.,-20.),(x,-26.,3.),12.,9.,X,STONE,1.35)
        m.box((x,-3.,-10.),(13.,9.,20.),STONE)
    m.box((0.,-10.,164.),(329.,23.,9.),IRON)
    m.box((0.,-28.,166.),(331.,7.,6.),SASH)
    # Solid spandrels behind the corner radii, short of the glazing.
    m.box((0.,-7.,149.),(326.,15.,25.),IRON)


def studio_attic(m):
    """Small corner loggias flanking the library windows."""
    k=m.lod
    m.section("library casements")
    for i,x in enumerate((-236.,-85.,0.,85.,236.)):
        w=42 if abs(x)>100 else 39
        bay_light(m,Vector((x-w,-.4,0)),Vector((x+w,-.4,0)),11.,111.,i+1,arch=27.)
        frame(m,x,-4.1,84.,w-2.,32.,6.3,7.,STONE)
        if k==0:
            m.box((x,-7.,116.),(10.,9.,13.),STONE,.6)
    for s in (-1.,1.):
        m.section("end balcony")
        x=s*236.
        m.box((x,-25.,7.),(127.,51.,10.),STONE,1.)
        m.box((x,-45.,43.),(124.,10.,5.),STONE,.65)
        for a in (-57.,57.):
            m.box((x+a,-23.,43.),(10.,42.,5.),STONE,.5)
            m.box((x+a,-45.,26.),(10.,10.,30.),STONE,.8)
            m.box((x+a,-45.,46.),(12.,12.,5.),STONE,.9)
            m.beam((x+a,-3.,-22.),(x+a,-31.,5.),11.,10.,X,STONE,1.)
        # Balusters are turned stone. Retain a separate air gap at
        # each side even when the sculpted collars drop out at LOD2.
        shape=([(12.,4.5),(17.,3.8),(23.,2.4),(29.,4.3),(34.,3.9),
                (37.,2.2),(39.,4.),(41.,4.)] if not k
               else [(12.,4.),(24.,2.7),(32.,4.),(41.,3.1)] if k==1
               else [(12.,3.9),(41.,3.9)])
        for a,y in [*((u,-45.) for u in range(-42,43,14)),
                    *((u,v) for u in (-57.,57.) for v in (-12.,-26.))]:
            m.turn((x+a,y,0.),shape,STONE,(8,6,4)[k],pi/4)


def studio_wings(m):
    """Old rooms below the studio. The small outer arches belong
    to the rooms that flank the oriel, not to a second glass wall.
    """
    k=m.lod
    m.section("apartment lights")
    for i,x in enumerate((-232.,-109.,0.,109.,232.)):
        lo=11. if x==0 else 26.
        bay_light(m,Vector((x-39.,-.55,0)),Vector((x+39.,-.55,0)),lo,115.,i+3)
        if k<2:
            m.box((x,-6.,121.),(82.,13.,4.5),STONE,.5)
    for s in (-1.,1.):
        x=s*236.
        m.section("stair lantern")
        # A high reveal with a divided fan and a finely turned left
        # and right jamb. Bearings sit on the actual string course.
        bay_light(m,Vector((x-39.,-.5,0)),Vector((x+39.,-.5,0)),165.,274.,0,arch=32.)
        frame(m,x,-6.,242.,39.,38.,8.,10.,STONE)
        for dx in (-42.,42.):
            if k==0:
                m.turn((x+dx,-6.,0.),[(145.,7.),(158.,7.),(162.,4.5),
                     (224.,3.63),(230.,4.42),(234.,6.),(242.,6.)],"rose_plaster",8)
            else:
                m.box((x+dx,-6.,194.),(8.,9.,97.),"rose_plaster")
            m.box((x+dx,-5.,242.),(16.,13.,6.),STONE)
        m.box((x,-7.,284.),(93.,16.,5.),STONE)
        for d in (-1.,1.):
            m.beam((x+d*49.,-8.,286.),(x,-8.,301.),15.,4.5,Y,STONE,.64)
        if k<2:
            m.skin([[Vector((x+a,y,h)) for a,h in ((-45.,286.),(45.,286.),(0.,300.))]
                    for y in (1.,-8.)],"rose_plaster")
            m.hoop((x,-8.53,291.),4.2,2.,Y,STONE,n=12,depth=2.)
    m.section("small iron balcony")
    # Only the full-height middle opening has access.
    m.box((0.,-21.,6.),(173.,43.,9.),STONE,.71)
    for s in (-1.,1.):
        x=80.*s
        m.beam((x,-42.,47.),(x,-1.,47.),3.84,4.,X,IRON,.52)
        m.beam((x,-42.,14.),(x,-1.,14.),2.49,3.,X,IRON)
        for y in (-41.,-28.,-15.,-4.):
            m.round((x,y,11.),(x,y,46.),1.6 if y==-41. else 1.,X,IRON)
        m.beam((x*.82,-31.,3.),(x*.82,-3.,-15.),6.,6.,X,IRON)
    for z,w in ((47.,4.),(14.,2.6)):
        m.beam((-82.,-41.,z),(82.,-41.,z),w,w,Y,IRON,.41)
    for x in range(-70,71,10 if k<2 else 20):
        m.box((x,-41.,30.),(1.75,2.,30.),IRON)
        if not k and not x%20:
            m.hoop((x,-42.,30.),6.8,1.7,Y,COPPER,12,depth=1.42)


def studio_roof(m):
    """A north-light and two stone dormers in the mansard roof.

    The supporting roof plane is 12 HU proud of the wall at the eave,
    falling back 92 units over the 116-unit rise. The glazing stands
    clear of it, including at the lowest detail.
    """
    k=m.lod
    along=Vector((0.,92.,116.)).normalized()
    out=Vector((0.,-116.,92.)).normalized()
    def pos(x,t,d):
        return Vector((x,-12.,0.))+along*t+out*d

    m.section("exposure roof")
    m.beam(pos(-146.,74.,3.5),pos(146.,74.,3.5),144.,5.,along,"bath_glass")
    for t in (3.,74.,145.):
        m.beam(pos(-150.,t,7.),pos(150.,t,7.),5.1,4.6,along,COPPER,.68)
    for x in range(-144,145,36):
        w=4.6 if x%72==0 else 2.2
        m.beam(pos(x,3.,6.82),pos(x,145.,6.82),w,w,X,COPPER)
    if k<2:
        # Two vent lights lifted off the main plane, out of step as
        # the latch on the second light has worn through.
        for x,t in ((-54,7.),(90,16.)):
            a,b=pos(x,79.,t+9.),pos(x,112.,11.)
            m.beam(a,b,31.,2.3,X,GLASS)
            m.beam(pos(x-16.,79.,t+9.),pos(x+16.,79.,t+9.),4.,4.,along,IRON)
            for dx in (-16.,16.):
                m.beam(a+X*dx,b+X*dx,2.9,3.,X,IRON)
                m.beam(a+X*dx,pos(x+dx,91.,6.),1.55,1.57,X,IRON)
    # Return the sloping sides into the roof so no strip of sky can
    # be seen behind a dormer when approached along the tram line.
    for s in (-1.,1.):
        x=s*230.
        m.section("dormer")
        profile=[(-48.,0.),(48.,0.),(48.,82.),(43.,116.),(-43.,116.),(-48.,82.)]
        m.skin([[Vector((x+a,y,z)) for a,z in profile] for y in (87.,-12.6)],STONE)
        # The side faces of this cheek extend only to the roof line.
        bay_light(m,Vector((x-29.,-13.,0)),Vector((x+29.,-13.,0)),9.,84.,1,arch=24.)
        frame(m,x,-17.,60.,27.,27.,7.5,9.,STONE)
        for side in (-1.,1.):
            m.box((x+side*36.,-18.,38.),(9.,11.,72.),STONE,.82)
            if k<2:
                m.beam((x+side*47.,-6.,72.),(x+side*77.,-6.,5.),12.,14.,Y,STONE,1.3)
                m.hoop((x+side*63.,-14.,19.),11.,4.,Y,STONE,14,depth=7.)
                m.box((x+side*36.,-19.,73.),(17.,12.,7.),COPPER,.85)
        m.box((x,-17.5,89.),(16.,14.,13.),STONE,.83)
        if k<2:
            m.hoop((x,-14.2,102.),10.,3.1,Y,COPPER,18,depth=6.)
        m.box((x,37.,117.),(104.,117.,10.),STONE,.86)
        m.box((x,35.,124.),(112.,126.,5.),COPPER,.78)
        m.beam((x-s*56.,-29.,124.),(x+s*56.,-29.,124.),4.,6.,Y,IRON)


def studio_door(m):
    """Fanlight, keyed archivolt and pilasters of the pass door."""
    k=m.lod
    m.section("old fanlight")
    pts=[(43.*cos(i*pi/18),112.+31.*sin(i*pi/18)) for i in range(19)]
    m.skin([[Vector((x,y,z)) for x,z in pts] for y in (-3.,-5.)],GLASS)
    m.beam((-47.,-8.,111.),(47.,-8.,111.),9.,6.,Y,WOOD,1.)
    frame(m,0.,-7.,112.,43.,31.,4.6,6.,WOOD)
    for i in (-2,-1,0,1,2):
        a=(i+3)*pi/6
        m.beam((5.*cos(a),-6.,112.+4.*sin(a)),(42.*cos(a),-6.,112.+30.*sin(a)),2.1,1.8,Y,IRON)
    m.round((0.,-5.,112.),(0.,-12.,112.),6.,X,IRON,16)
    m.section("enclosed gateway")
    frame(m,0.,-10.,112.,51.,37.,10.,15.,STONE)
    if k<2:
        frame(m,0.,-16.,112.,56.,41.,3.6,6.,STONE)
        frame(m,0.,-15.,112.,46.,34.,3.,4.,IRON)
    for s in (-1.,1.):
        x=s*52.
        m.box((x,-9.,51.),(13.,20.,102.),STONE)
        m.box((x,-10.,16.),(20.,22.,31.),"socle",.74)
        m.box((x,-11.,32.),(21.,22.,4.),STONE,.6)
        m.box((x,-10.,103.),(20.,22.,12.),STONE,.96)
        m.box((x,-10.,110.),(24.,24.,5.),STONE,.59)
        if not k:
            m.round((x,-19.,34.),(x,-19.,98.),3.12,X,STONE,12)
            m.box((x,-16.,101.),(12.,16.,6.),STONE,.69)
        # Handle hardware sits against a fixed double door.
        m.box((s*6.,-4.6,50.),(4.2,2.,12.),IRON,.49)
        if k<2:
            m.hoop((s*6.,-8.7,49.),3.51,1.18,Y,IRON,16,depth=1.54)
            m.round((s*6.,-4.,52.43),(s*6.,-9.,52.43),1.28,X,IRON)
    m.skin([[Vector((a,y,z)) for a,y in ((-w,-24.),(w,-24.),(w,-6.),(-w,-6.))]
            for w,z in ((7.,141.),(11.,157.))],STONE)


def studio_case(m):
    """A display once used for proofs. Hinges and turn keys on the
    inside edge of the rebate. The glass is gone. Order slips are still pinned below the mounts.
    The portrait frames are original game props hung against this case.
    """
    q=m.lod
    m.section("old photographic display")
    for s in (-1.,1.):
        x=s*66.
        m.box((x,-14.,41.),(5.,10.,81.),WOOD,.64)
        m.box((x,-14.,4.),(7.,13.,8.),IRON,.78)
        if not q:
            m.box((x,-18.8,77.),(8.,4.,6.),IRON,.67)
            m.box((x,-18.8,11.),(8.,4.,4.),IRON,.4)
        if q<2:
            m.round((x,-19.,14.),(x,-19.,74.),1.03,X,IRON)
    m.box((0.,-14.,3.),(128.,10.,6.),WOOD)
    m.box((0.,-14.,79.5),(128.,10.,6.),WOOD)
    m.box((0.,-14.,84.),(142.,16.,3.),IRON,.5)
    m.box((0.,-15.,-2.),(142.,17.,5.),STONE,.62)
    m.box((0.,-16.,8.),(128.,6.,3.),WOOD)
    m.box((0.,-15.,60.),(128.,8.,3.),WOOD)
    for i in (-1.,1.):
        x=i*21.25
        m.box((x,-16.,34.),(3.,5.,51.),SASH,.42)
        m.box((x,-15.,69.),(3.,7.,16.),WOOD)
        if q<2:
            for z in (15.,52.):
                m.round((x+.58,-19.43,z-2.),(x+.58,-19.43,z+2.),.8,X,IRON)
    if q==2:
        return
    for x in (-42.,0.,42.):
        m.box((x,-10.37,14.),(30.,.74,5.),"newsprint")
        m.round((x,-10.6,15.),(x,-11.85,15.),.68,X,IRON)
        if not q:
            for s in (-1.,1.):
                m.round((x+s*14.,-10.6,14.),(x+s*14.,-12.,14.),.59,X,IRON)
    m.section("cut retaining cords")
    # The middle plate has been removed. Its two hanging hooks and
    # the light print on the felt are all that remain.
    for s in (-1.,1.):
        m.round((s*7.,-10.,47.),(s*7.,-12.,47.),.68,X,IRON)
        m.beam((s*7.,-11.,47.),(s*8.,-11.3,42.),.81,.82,Y,IRON)
    if not q:
        for s in (-1.,1.):
            m.box((s*61.,-20.,32.),(3.,1.4,7.),IRON,.58)
            m.round((s*61.,-21.,32.),(s*61.,-23.,32.),.76,X,IRON)
