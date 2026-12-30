"""The old stone plant. Blender meshes in the assembly coordinates of quarry_drawing.

The lifting belt no longer feeds open hoppers. The line has been occupied
by closed boxcars. Keep its rail gauge clear all the way through the tip.
"""
from math import sin, cos, pi, hypot
from mathutils import Vector
from quarry_drawing import RUN, RISE, SHOES, SPANS, TRUSS_DEPTH, BAY_LEG, WEST_GAP, inlet_point

X, Y, Z = Vector((1,0,0)), Vector((0,1,0)), Vector((0,0,1))
IRON, EDGE, SHEET, STEEL = "oxidised", "enamel", "tin", "zinc"
RED, CORR = "mill_red", "roll_iron"


def arc(n, r, lip=0):
    # Open at the bottom, with a folded edge. Looking into the upper
    # end of the belt, the outer skin runs anticlockwise from the right.
    def strip(k, radius):
        a = k*pi/n
        return radius*cos(a),radius*sin(a)
    return ([(r,-lip)] + [strip(j,r) for j in range(n+1)] + [(-r,-lip),
            (1.4-r,-lip)] + [strip(j,r-1.4) for j in reversed(range(n+1))] + [(r-1.4,-lip)])


def carrier(m, a, b, section, mat):
    # Cut both ends on a plumb line, even at the change of grade.
    m.skin([[Vector((s,u,s*RISE/RUN+z)) for u,z in section] for s in (a,b)],mat)


def quarry_span(m):
    """One five-panel lattice girder, from the receiving bunker to the head house."""
    if m.lod == 3:
        carrier(m,0,RUN,[(-44,-57),(44,-57),(44,8),(28,37),(0,44),(-28,37),(-44,8)],IRON)
        return
    m.section("galvanised barrel cover")
    carrier(m,.32,RUN-.32,arc((22,12,7)[m.lod],42,7),CORR)
    if m.lod < 2:
        for j in ([0,1,2,3,4] if not m.lod else [0,2,4]):
            centre = j*RUN/5
            carrier(m,centre-2.5,centre+2.5,arc(16 if not m.lod else 10,43.3,8),IRON)
    m.section("belt and return stretch")
    carrier(m,.31,RUN-.31,[(-41,-10),(41,-10),(41,-5),(-41,-5)],EDGE)
    for side in (-1,1):
        t = side*40
        def p(s,z,normal=0):
            return s,t+side*normal,s*RISE/RUN+z
        for z in (-9,-59):
            m.beam(p(.5,z),p(RUN-.5,z),9,8.7,Y,IRON,.5)
        m.section("Warren truss "+("outer" if side<0 else "inner"))
        m.beam(p(0,-57),p(0,-8),9,11,Y,IRON,.65)
        for j in range(5):
            a,b = j*RUN/5,(j+1)*RUN/5
            bot,top = (-57,-10) if j%2 else (-10,-57)
            m.beam(p(a,bot),p(b,top),5,6,Y,RED)
            if not m.lod:
                m.box(p(a,bot,4.9),(14,1.6,14),IRON,.36)
                m.round(p(a,bot,5.5),p(a,bot,7.4),1.8,Z,EDGE,8)
    if m.lod < 2:
        m.section("cross ties")
        for j in range(0,5,1 if m.lod==0 else 2):
            s = j*RUN/5
            z = s*RISE/RUN-59
            m.beam((s,-38,z),(s,38,z),5,6,X,IRON)
            if not m.lod:
                m.round((s,-40,z+11),(s,40,z+11),3.8,Z,EDGE)
        if not m.lod:
            carrier(m,.34,RUN-.34,[(-30,-45),(30,-45),(30,-42),(-30,-42)],EDGE)


def pier(m,height):
    # The deck bearing lands on the sloped underside of a chord. Leave
    # the space between each pair of feet walkable even at the lower bend.
    m.section("opposed columns")
    stop = height-19
    for d in (-1,1):
        y = d*BAY_LEG
        if m.lod == 2:
            m.box((0,y,stop*.5),(14,15,stop),IRON)
        else:
            m.box((0,y,stop*.5),(3,14,stop),IRON)
            for sign in (-1,1):
                m.box((0,y+sign*7,stop*.5),(15,2.4,stop),RED,.5)
        m.box((0,y,3),(32,32,6),IRON,.6)
        if not m.lod:
            for i in (-10,10):
                for j in (-11,11):
                    m.turn((i,y+j,6),[(-.5,2.1),(1.4,2.1),(1.4,1.25),(3,1.25)],EDGE,6)
        m.beam((0,y,stop-54),(0,d*25,stop),7,8,X,IRON,.65)
        # Bearing cap follows the actual grade rather than sticking up
        # through the carrying girder at the lower end.
        m.beam((-9,d*40,height-1.9-9*RISE/RUN),(9,d*40,height-1.9+9*RISE/RUN),
               14,4.5,Y,EDGE,.41)
    m.section("bracket and splice")
    m.box((0,0,height-11.6),(19,180,14.8),IRON,.64)
    if m.lod < 2:
        for h in (stop+.5,height-4.6):
            m.box((0,0,h),(24,184,2.7),RED,.42)
    if height>150:
        low = height*.45
        m.box((0,0,low),(12,144,9),IRON)
        for d in (-1,1):
            m.beam((d*3,-71*d,low),(d*3,71*d,stop),3.6,6,X,RED)
            if not m.lod:
                m.box((0,d*71,low),(22,4,21),IRON,.5)


def quarry_bent_low(m):
    pier(m,SPANS[0][1])


def quarry_bent_high(m):
    pier(m,SPANS[1][1])


def quarry_standard(m):
    """Rolled H-post. z=0 on top of the concrete, shoulder at 348."""
    if m.lod == 3:
        m.box((0,0,174),(15,18,348),IRON)
        return
    m.section("bearing")
    m.box((0,0,3),(29.5,34,6),IRON,1)
    m.box((0,0,345),(26,30,6),IRON,.8)
    if m.lod == 2:
        m.box((0,0,174),(15,18,338),RED)
        return
    m.section("web")
    m.box((0,0,174),(2.6,15,338),IRON)
    for d in (-1,1):
        m.box((0,d*8,174),(16,2.5,338),RED,.44)
        m.box((d*4,0,57),(7,2.6,102),IRON,.4)
        m.box((d*4,0,289),(7,2.6,103),IRON,.4)
        for h in (48,171,299):
            m.box((d*8,0,h),(1.8,27,38),IRON,.37)
            if not m.lod:
                for z in (h-12,h,h+12):
                    for y in (-8.7,8.7):
                        m.round((d*8.7,y,z),(d*10.4,y,z),1.37,Z,EDGE)
        if not m.lod:
            for y in (-13,13):
                m.turn((d*10,y,6),[(-.3,2.6),(2.6,2.6),(2.6,1.5),(4,1.5)],EDGE,6)


def flat_ring(h,x,y,cut):
    return [Vector((a,b,h)) for a,b in (
        (x-cut,y),(-x+cut,y),(-x,y-cut),(-x,-y+cut),
        (-x+cut,-y),(x-cut,-y),(x,-y+cut),(x,y-cut))]


def quarry_hopper(m):
    """Twin-track loader, with the older timber buildings long gone.

    Measurements from the post seating level. Both swing arms are parked,
    and the last chute stops well above the crown of the western vans.
    """
    if m.lod == 3:
        m.skin([flat_ring(*r) for r in ((187,20,27,4),(363,84,123,11),
                                        (398,102,146,8),(580,102,146,8))],SHEET)
        return
    m.section("portal ties and cross bracing")
    a,b=SHOES
    for d in (-1,1):
        for z in (348+12,385):
            m.box((d*a,0,z),(19,290,19),IRON,.8)
        m.box((0,d*b,362),(158,22,24),IRON,.9)
        # Angle knees stop clear of the loading gauge. No web crosses it.
        for e in (-1,1):
            m.beam((d*a,e*b,248),(d*a,e*34,352),6,10,X,IRON)
            m.beam((d*a,e*b,46),(d*a,0,171),7,9,X,RED)
            m.beam((d*a,e*b,170),(d*a,0,299),7,9,X,RED)
            if m.lod<2:
                m.beam((d*a,0,46),(d*a,e*b,175),4,5,X,IRON)
        for z in (46,171,299):
            m.box((d*a,0,z),(11,246,8),IRON,.58)
    m.section("feed and gate")
    m.skin([flat_ring(*r) for r in ((188,23,30,4),(203,23,30,4),
                                    (357,74,116,14),(373,74,116,14),
                                    (394,99,145,13),(568,99,145,13))],SHEET)
    for h,x,y in ((190,27,34),(356,76,118),(395,103,149),(490,102,148),(568,105,151)):
        m.skin([flat_ring(h+z,x,y,11) for z in (-4,4)],IRON)
    if m.lod < 2:
        for d in (-1,1):
            m.box((d*26,0,204),(4,76,18),IRON,.7)
            m.round((d*27,0,209),(d*50,0,209),6,Y,RED)
            m.beam((d*42,0,209),(d*57,-37,277),4,6,X,IRON)
            m.round((d*57,-37,277),(d*73,-36,352),2.6,Y,EDGE)
            for e in (-1,1):
                m.beam((d*21,e*28,205),(d*72,e*113,353),4,5,X,IRON)
                m.beam((d*90,e*143,394),(d*90,e*143,569),6,12,X,RED)
            for y in (-97,-49,0,49,97):
                m.box((d*100,y,480),(5,5,173),IRON)
            for x in (-54,0,54):
                m.box((x,d*146,480),(5,4,173),IRON)
    if m.lod < 2:
        m.section("catwalk with folded toes")
        for x in (-1,1):
            runs = [(-160,160)] if x>0 else [(-160,WEST_GAP[0]),(WEST_GAP[1],160)]
            for a,b in runs:
                m.box((x*122,(a+b)*.5,571),(44,b-a,4),SHEET,.63)
                m.box((x*142,(a+b)*.5,576),(3.2,b-a-.5,8),RED,.26)
                n = max(1,round((b-a-10)/51))
                for i in range(n+1):
                    y = a+5+(b-a-10)*i/n
                    m.round((x*142,y,578),(x*142,y,619),1.35,n=7)
                    if n>1 or not i:
                        m.beam((x*101,y,535),(x*136,y,570),3.3,4,Y,IRON)
                for z in (599,619):
                    m.round((x*142,a+4,z),(x*142,b-4,z),1.6,X,IRON)
                    if x<0:
                        y = b-5 if a<0 else a+5
                        m.round((x*142,y,z),(x*107,y,z),1.5,Y,IRON)
            m.box((0,x*154,571),(200,16,4),SHEET)
            for z in (599,619):
                m.round((-142,x*155,z),(142,x*155,z),1.6,Y,IRON)
            for a in (-72,0,72):
                m.round((a,x*155,572),(a,x*155,619),1.35,n=7)


def quarry_head(m):
    """Riveted sheet siding, roof monitor and a recessed bank of air louvres.

    With the catwalk at 571, the low diagonal carrier meets this west
    return at local (-108,54,637). The bearing slot is beneath the eaves.
    """
    if m.lod == 3:
        m.box((0,0,649),(216,304,150))
        return
    m.section("drive enclosure")
    m.box((0,0,644),(216,304,142),RED)
    for d in (-1,1):
        for x in (-108,108):
            m.box((x,d*152,645),(8,9,144),IRON,.8)
        m.box((0,d*152,578),(227,7,10),IRON)
        if m.lod < 2:
            for y in (0,74,119):
                if y==0 and d==1:
                    continue
                for x in (-108,108):
                    m.box((x,d*y,647),(6,5,126),IRON)
            # A cool band of narrow louvres reads against the red iron,
            # even with a backlit sky. No self-illuminated windows.
            m.box((0,d*154,657),(168,4,58),SHEET)
            for x in (-83,-28,28,83):
                m.box((x,d*158,657),(5,8,68),IRON)
            for z in (626,688):
                m.box((0,d*159,z),(174,11,5),IRON)
            if not m.lod:
                for z in range(635,687,9):
                    m.beam((-82,d*159,z),(82,d*159,z),4,10,
                           Vector((0,.925,d*.38)),STEEL)
    m.section("standing seam roof")
    m.sweep([(0,-152,0),(0,152,0)],
            [(-108,-713),(-108,-718),(0,-762),(108,-718),(108,-713)],X,SHEET)
    for d in (-1,1):
        m.beam((0,0,764),(d*133,0,710),352,8,Y,STEEL)
        m.box((d*132,0,709),(6,355,12),IRON,.55)
        if m.lod < 2:
            for y in (-174,174):
                m.beam((0,y,764),(d*133,y,710),5,12,Y,IRON,.61)
    m.box((0,0,768),(12,356,6),IRON,.8)
    m.box((0,-16,776),(65,151,55),SHEET)
    m.sweep([(0,-91,0),(0,59,0)],[(-33,-802),(0,-822),(33,-802)],X,SHEET)
    for d in (-1,1):
        m.beam((0,-16,823),(d*43,-16,802),173,6,Y,STEEL)
        if m.lod < 2:
            m.box((d*33,-16,788),(3,134,24),EDGE)
            for h in (781,790,799):
                m.box((d*35,-16,h),(6,133,3),IRON)
    # A wide raking hood covers the oblique termination at LOD 1 too.
    # Orient the plate through its thickness. The large exposed cap now
    # uses both axes of the sheet instead of stretching a strip of enamel.
    m.section("receiving throat")
    m.beam((-132,61,624),(-106,61,624),126,127,Y,SHEET,.85)
    if m.lod < 2:
        for y in (-3,126):
            m.box((-121,y,626),(30,7,128),IRON,.65)
        m.box((-121,61,691),(33,139,6),STEEL,.7)
        m.box((-119,61,557),(37,136,8),IRON,.7)
        # The intersection with the vertical end plate is an ellipse.
        # Lay a folded collar around the actual cut, including the small
        # change of height from one side of the pitched hood to the other.
        def throat(x):
            return [Vector(inlet_point(x, u, z))
                    for u,z in arc(24 if not m.lod else 12,46,11)]
        m.skin([throat(-143),throat(-130)],RED)
        if not m.lod:
            for y in (5,118):
                m.box((-134,y,622),(6,5,119),IRON,.47)
                for z in (571,600,643,674):
                    m.round((-136,y,z),(-139,y,z),1.9,Y,STEEL,n=6)


def quarry_roof(m):
    """Raised ridge and a gravity vent. Bearing line is the top of the booth."""
    m.section("rafter tails and edge flashing")
    for d in (-1,1):
        m.beam((0,0,64),(0,d*145,-3),311,5,X,STEEL)
        m.box((0,d*145,-5),(318,5,9),IRON,.51)
        if m.lod < 2:
            for x in (-152,-132,-90,-45,0,45,90,132,152):
                m.beam((x,0,60),(x,d*145,-7),5,7,X,"sleeper")
            for x in (-155,155):
                m.beam((x,0,63),(x,d*145,-4),3.5,10,X,RED)
        if not m.lod:
            for x in range(-141,142,47):
                m.beam((x,0,67),(x,d*145,0),2,3,X,IRON)
    m.box((0,0,66),(317,7,6),IRON)
    m.section("doghouse")
    m.box((-55,0,70),(100,67,50),SHEET)
    m.sweep([(-105,0,0),(-5,0,0)],[(-33,94),(33,94),(0,111)],Y,SHEET)
    for d in (-1,1):
        m.beam((-55,0,114),(-55,d*44,92),121,5,X,STEEL)
        m.box((-55,d*34,78),(88,4,25),EDGE)
        if m.lod < 2:
            for h in (70,77,84,91):
                m.box((-55,d*37,h),(91,7,2.4),IRON,.4)
    if not m.lod:
        m.section("gravity vents")
        for x in (56,96):
            m.turn((x,54,0),[(22,10),(55,10),(58,8),(75,8),(76,16),(81,16),(87,5)],
                   IRON,16)
            m.turn((x,54,0),[(42,13),(46,12),(50,10)],STEEL,16)


def quarry_sash(m):
    """128x64 rolling-mill window. Looking into the room along -Y."""
    m.section("lintel and pressed sill")
    m.box((0,-6,1.75),(128,21,3.5),"cutstone",.55)
    m.box((0,-5.2,62),(128,9,4),IRON,.41)
    for x in (-62,62):
        m.box((x,-5.2,31.7),(4,8,56.6),IRON)
    for x in (-30,0,30):
        m.box((x,-5.2,31.7),(2 if x else 3,5,56.6),IRON,.31)
    m.box((0,-5.3,37),(120,3.7,2),EDGE,.23)
    if m.lod < 2:
        for end in (-1,1):
            for x in (-62,62):
                m.box((x,-5+end*5.5,32),(5.6,3,58.7),RED,.47)
            m.box((0,-5+end*5.5,62),(130,3,5),RED,.38)
        if not m.lod:
            for x in (-30,0,30):
                m.box((x,-2.2,31.7),(3.3,1.42,56.6),RED,.29)
                m.box((x,-8.1,31.7),(3.3,1.42,56.6),IRON,.29)


def quarry_deck(m):
    """Tension brackets below a stock-railed service platform. +Y is the room."""
    m.section("cantilevers")
    for x in (-124,-64,0,64,124):
        m.beam((x,0,-9),(x,-72,-9),7,9,X,IRON,.55)
        m.beam((x,-1,-85),(x,-65,-11),5,7,X,IRON,.33)
        if m.lod<2:
            m.box((x,-1.8,-53),(14,4,94),IRON,.7)
            if not m.lod:
                for h in (-19,-67,-93):
                    m.round((x,-3.5,h),(x,-6.3,h),2,X,EDGE)
    m.box((0,-70,-7.5),(264,5,11),RED,.55)
    if m.lod < 2:
        for x in (-130,130):
            m.box((x,-34,-7.5),(4,68,11),RED,.52)
    m.section("ladder returns")
    n = (10,7,5)[m.lod]
    for x in (-107,-83):
        m.sweep([(x,-79,-15),(x,-79,21),(x,-77,27),(x,-72,30),(x,-66,29),
                 (x,-62,24),(x,-62,0)],[(1.7*cos(2*pi*i/n),1.7*sin(2*pi*i/n))
                                         for i in range(n)],X,IRON)


def quarry_tail(m):
    """Cover protecting the bottom idler where it meets the retaining wall."""
    m.section("bearing frame")
    m.box((4,0,44),(12,126,11),IRON,.5)
    for d in (-1,1):
        m.box((4,d*58,-12),(12,10,104),IRON,.65)
        m.beam((1,d*58,43),(1,d*58,-63),20,4,Y,RED,.52)
        if m.lod < 2:
            m.box((13,d*57,-26),(15,24,33),SHEET,.69)
            m.round((12,d*47,-27),(12,d*76,-27),9,X,IRON,14)
    m.box((11,0,-70),(24,146,13),IRON,.85)
    if not m.lod:
        for z in (-54,0,36):
            for d in (-1,1):
                m.round((10,d*58,z),(15,d*58,z),2.3,Y,EDGE,7)
        for d in (-1,1):
            m.beam((0,d*57,47),(24,d*57,55),8,5,Y,RED,.55)
        m.beam((0,0,56),(39,0,57),147,5,Y,STEEL,.45)


def quarry_throat(m):
    """Bolted gangway between the cut-down street barrier and the freight van.

    The cast jambs lean back above the waist. The van has a square rear jamb
    and its ribbed floor sits ten units above the ballast. Bridge both here.
    The origin is on the centre line, directly under the electric screen.
    """
    def ramp(width, bottom):
        m.skin([[Vector((x,y,h)) for y,h in
                 ((-width,bottom),(width,bottom),(width,z),(-width,z))]
                for x,z in ((-35,.8),(77.35,10))], IRON)

    if m.lod == 3:
        # Four disconnected convex pieces. A single convex hull would fill
        # the doorway and strand the captive after the field drops.
        ramp(47,-1)
        for y in (-48,48):
            m.box((36,y,58),(83,5,103))
        m.box((43,0,112),(71,121,11))
        return

    m.section("toe plate and traction cleats")
    ramp(47.6,-.55)
    if m.lod < 2:
        for a in (-1,1):
            m.beam((-35,a*44,.8),(77,a*44,10),3.2,1.35,Y,STEEL,.28)
        for k in range(2,14,1 if not m.lod else 2):
            x = k*7.9-35
            z = .8+9.2*(x+35)/112.35
            m.beam((x,-41,z),(x,41,z),1.63,.69,X,EDGE,.18)
    for sign in (-1,1):
        m.section("returned steel cheek "+str(sign))
        y = 46.6*sign
        # Inner faces are set back from the stamped shield, leaving
        # the old fastening lugs clear on the outside of each cheek.
        section = [(-7,1),(77.5,1),(77.5,107),(7.8,107),(-7,70)]
        # Survey the inside edge of the medium barrier, not its
        # maximum extent. Its feet lean out, then return at the head.
        jamb = [(-6,2),(1,2),(17,101),(17,106.6),(5,106.6),(-15.4,66),(-15.4,53)]
        t = sign*50
        m.skin([[Vector((x,k,z)) for x,z in jamb] for k in (t+3.9,t-3.9)],IRON)
        # Close the 16 HU rebate between this cheek and the wider
        # freight opening. A continuous end plate carries both straps.
        m.box((75.9,54.65*sign,59.9),(4.1,17.3,119.6),EDGE,.34)
        # X,Z cross section extruded in -Y.
        m.skin([[Vector((x,t,z)) for x,z in section] for t in (y+1.1,y-1.1)],EDGE)
        if m.lod < 2:
            for x in (16,69):
                m.beam((x,y,6),(x,y,106.5),5.6,5.6,X,IRON,.8)
            m.beam((18,y,9),(67,y,103),5.1,3.9,Y,STEEL,.51)
            if not m.lod:
                # Luminous edges come from the standard field and its
                # twin insulators. The frame itself is unpowered steel.
                m.round((-3,y,5),(-3,y,69),2.8,Y,IRON,10)
                for k in range(6):
                    z = 15+k*10
                    m.round((-3,y,z),(-3,y,z+3),3.3,Y,STEEL,9)
                for x in (16,69):
                    for z in (16,90,99):
                        m.round((x,y-3.7,z),(x,y+3.7,z),1.43,Z,STEEL,6)
    m.section("drip hood")
    # A folded rain cover, with a hem and a drip clear of the door.
    m.skin([[Vector((x,y,z)) for x,z in
             ((7.5,106),(77.25,106),(77.25,120),(65,120),(12,113),(7.5,111))]
            for y in (62,-62)],IRON)
    if m.lod < 2:
        for y in (-57,-31,0,31,57):
            m.beam((10,y,112),(68,y,119.75),2.7,2.85,Y,STEEL,.34)
        m.box((7,0,107.5),(3,125,4),EDGE,.39)
        if not m.lod:
            for sign in (-1,1):
                for z in (30,85):
                    m.box((73.2,54*sign,z),(2.1,16.6,14),IRON,.63)
                    for rise in (-4,4):
                        m.round((72.3,sign*56,z+rise),(70,sign*56,z+rise),1.68,Z,EDGE,6)


def quarry_mast(m):
    """Short cable riser clamped to the generator's rear bulkhead.

    Pivot at the trailer axle datum. Move the feed up before crossing the
    road so neither the service hatch nor the driver's sight line is cut.
    """
    a,b = -62,17
    m.section("mount and pipe")
    m.round((a,b,42),(a,b,156),1.83,Y,IRON,12)
    if m.lod < 2:
        for h in (45,61):
            m.box((-62.9,b,h),(7.8,10,4.2),EDGE,.58)
            if not m.lod:
                for side in (-1,1):
                    m.round((-66.5,b+3.3*side,h),(-68,b+3.3*side,h),1.16,Y,STEEL,6)
    m.beam((a,b,144),(-25,b,71),2.55,2.55,Y,IRON,.3)
    m.beam((a,b,145),(a,-17,64),2.75,2.75,X,IRON,.28)
    m.section("porcelain strain insulator")
    m.turn((a,b,153),[(0,2.3),(6,3.4),(13,2.44)],EDGE,10 if not m.lod else 6)
    if m.lod < 2:
        for height in (155,159,163):
            m.turn((a,b,height),[(0,4.9),(1,4.9),(2.3,2.45)],STEEL,12 if not m.lod else 6)
        m.round((a,b,166),(a,b,168),1.95,X,IRON)
    if not m.lod:
        # The smaller lead stays on the back face of the trailer.
        m.sweep([(a-3,b,158),(a-3,b,112),(a-6,b,92),(a-6,b,53),(a,b,51)],
                [(1,0),(.5,.87),(-.5,.87),(-1,0),(-.5,-.87),(.5,-.87)],Y,EDGE)


def quarry_spur(m):
    """Changeover links at the screen house. Back of the panel, at box centre.

    Pairs are different heights as well as different colours. The red pair
    crosses the top rail. The lower one leaves through the floor duct.
    """
    red, cold = RED, EDGE
    m.section("folded board")
    m.box((.61,0,0),(1.65,32,48),IRON,.22)
    m.box((1.58,0,0),(.62,29,45),SHEET,.13)
    for z in (-17,17):
        m.box((2.13,0,z),(1.31,27.6,5.8),EDGE,.29)
    if m.lod<2:
        for y in (-14.8,14.8):
            m.box((1.59,y,0),(2,1.28,47),IRON,.22)
            for z in (-22,22):
                m.round((2.3,y,z),(3.09,y,z),.76,Y,STEEL,6)
        for d in (-1,1):
            m.box((2,d*8,0),(2.7,2.8,12),IRON,.3)
            m.round((3,d*8,0),(4,d*8,0),.97,Z,EDGE,6)

    m.section("paired disconnects")
    for side in (-1,1):
        # Ducts pass through the wall above and below the board, not
        # through the door frame or the lowest pane of the window band.
        for c in (-1,1):
            y = 4.3*c
            tone = red if side>0 else cold
            def pt(x,h):
                return (x,y,h*side)
            if not m.lod:
                m.sweep([pt(8.8,10),pt(8.8,12.5),pt(8.7,14),pt(7.9,15.4),
                         pt(6.7,16.2),pt(5,16.9),pt(4.1,17.6),pt(3.8,22),
                         pt(3.8,25),pt(3.5,26.5),pt(2.7,27.3),pt(1.3,27.9),pt(0,28)],
                        [(.81*cos(i*pi/4),.81*sin(i*pi/4)) for i in range(8)],Y,tone)
                m.round(pt(-.6,28),pt(.78,28),1.74,Y,IRON)
            else:
                m.round(pt(8.7,10),pt(4,17.3),.86,Y,tone)
                m.round(pt(4,17),pt(3,25),.83,Y,tone)
            m.round(pt(2.6,17),pt(6.6,17),2.09,Y,STEEL,10)
            if m.lod<2:
                m.round(pt(6.4,17),pt(7.8,17),1.05,Y,IRON,6)
                for h in (3.6,4.5):
                    m.round(pt(h,17),pt(h+.41,17),2.31,Y,EDGE)
                m.round(pt(8.8,11),pt(8.8,12.8),1.32,Y,STEEL)
