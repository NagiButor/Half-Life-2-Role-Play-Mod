"""Civil Protection occupies the east stair tower at West Station.

The old arch and limestone sills bear the new fittings. Keep the other
office open. Nothing in the staff walk narrows the exit flight.
"""


def notice_frame(m):
    """A rigid hoarding suspended off the cornice, facing south.

    The origin sits below the stone window sill on the tower centre line.
    The big north-facing queue sign on the flyover is cloth. Here the paper
    goes onto folded sheet metal over two floors of requisitioned windows.
    """
    from mathutils import Vector
    from station_iron import X, Y, Z, EDGE, IRON, TIN, circle, clip_rect

    q = m.lod
    m.section("sill clamps")
    # Both pairs of shoes land on solid stone. The tie above is longer
    # to give the printed panel a slight downward tilt.
    for side in (-1,1):
        x = side*39.
        for z,reach in ((177.,15.),(444.,24.)):
            m.box((x,-3.,z),(14.,8.,10.),"armour",1.)
            m.beam((x,-4.,z),(x,-reach,z),7.,7.,X,IRON,.7)
        m.beam((x,-14.,174.),(x,-23.,447.),5.3,6.,X,TIN,.6)
        if q<2:
            for z in (179.,443.):
                m.round((x,0,z),(x,-9.,z),2.43,Z,IRON,9)
            m.beam((x,-2.5,308.),(x,-19.,308.),5.1,5.,X,IRON,.65)

    def place(x,z,depth):
        return Vector((x,-(z-177.)/30-depth,z))

    m.section("printed face")
    # Steel folds at the two joins support the paper. One continuous UV
    # chart avoids repeating the emblem at each join.
    rails = [(199.,19.9),(259.,20.5),(336.,20.1),(423.,20.3)]
    if q==2:
        rails=rails[::3]
    rings = [[place(x,z,d) for x,d in ((-56.,front),(56.,front),(56.,16.2),(-56.,16.2))]
             for z,front in rails]
    first=len(m.charts)
    m.skin(rings,"armour")
    for j,((a,_),(b,_)) in enumerate(zip(rails,rails[1:])):
        va = .996-.992*(a-199.)/224.
        vb = .996-.992*(b-199.)/224.
        m.charts[first+4*j] = ("bird",((.004,va),(.996,va),(.996,vb),(.004,vb)))

    m.section("pressed returns")
    for side in (-1,1):
        # Offset the returns from the printed edge. Neither angle hides
        # the wing tips at the extreme sides of the original poster.
        x=side*57.
        m.beam(place(x,197.,19.),place(x,425.,19.),3.5,7.,X,IRON,.67)
        if q<2:
            for z in (259.,336.):
                p=place(x,z,19.)
                m.beam(p,p-X*side*16.+Y*6.-Z*24.,4.2,3.9,Y,TIN,.49)
    for z in (198.,424.):
        m.beam(place(-60.,z,20.),place(60.,z,20.),4.,10.,Z,IRON,.64)
    if q==0:
        for s in (-54.,54.):
            for z in (204.,260.,335.,418.):
                m.round(place(s,z,19.4),place(s,z,21.7),1.16,Z,EDGE,8)

    m.section("window guards")
    # A standing observer behind the three slats can see the queue.
    # Leave the backing sash in the aperture between the louvres.
    for s in (-1,1):
        x = 39.*s
        m.box((x,0,104.),(5.4,10.,114.),IRON,.85)
    for z in (51.,66.,81.,133.,148.):
        m.beam((-38.,4.,z),(38.,4.,z),9.,16.,Y,"armour",.84)
    for z in (95.,105.,115.):
        m.sweep([(-38.,0.,z),(38.,0.,z)],
                clip_rect(14.,2.65,.54 if not q else 0),
                Vector((0.,1.,.41)).normalized(),IRON)
    # Corbel for the blue lamp. The plate ends just short of the staff
    # path outside the east office and does not touch the ground.
    m.section("watch light")
    m.box((39.,-21.5,109.),(19.,42.,5.),"armour",.93)
    m.beam((39.,-3.,74.),(39.,-35.,109.),8.,7.,X,IRON,.82)
    m.box((39.,-40.5,110.),(23.,15.,4.),TIN,1.)
    if q==2:
        return
    # The lower feeder drops to the lamp and runs back into the shutter,
    # inside a pair of wire guards. No cable crosses the sightline.
    m.section("supply")
    m.sweep([(38.,-14.,176.),(38.,-14.,153.),(45.,-14.,136.),
             (46.,-14.,120.),(45.,-21.,114.),(39.,-38.,114.)],
            circle(1.56,(9,6)[q]),X,IRON)
    if q==0:
        for x in (-39.,39.):
            for z in (51.,81.,133.,148.):
                m.round((x,0,z),(x,-7.6,z),1.8,Z,EDGE)
        for s in (-1,1):
            for z in (60.,75.,141.,156.):
                m.beam((s*30.,-1.,z),(s*37.,-1.,z+4.),1.64,1.54,Y,TIN,.25)


def east_office(m, step):
    from foundry import path as casting
    # Front of the first tower on the east wing. Keep the old balcony
    # and the easternmost turrets visible on both sides of the alteration.
    m.prop(casting("notice_frame"),(500,step-98,0),solid=0)
    m.prop("props_combine/combine_light002a",(539,step-138.5,111.59),-90,solid=0)
    m.lamp((537,step-157,142),(120,184,229),66,207)
