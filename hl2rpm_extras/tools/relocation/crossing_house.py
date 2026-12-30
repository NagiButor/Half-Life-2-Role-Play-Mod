"""The former crossing house, now a field repair post on the freight road.

The high living wing presents its gable to the lane. Its lower, storm-damaged
corner leads into the repair bench. The entrance, return to the yard and
unframed rear light are three different ways in. Both rooms belong to the
road, so a line of sight through the two doors survives without a load.
"""
from math import hypot

from architecture import CLIP, ND, Surface, fit, sides, wall
from east_fields import SITES
from foundry import path
from keeper_drawing import HALF_LEAF, HEAD, HINGE, roof
from railway import BASE, CONC, CURB, GRANITE, IRON, RUBBLE, STEEL, TIMBER, ZINC
from wayside import plant

X, Y, Z, _, _ = SITES["weigh"]
OUTSIDE = "plaster/plasterwall048a"
WORN = "plaster/plasterwall048d"
ROOM = "plaster/plasterwall043b"
BRICK = "brick/brickwall003a"
SOOT = "brick/brickwall044a"
CLAY = "tile/tileroof004a"
RAFTER = "wood/woodwall043a"
PAINT = "wood/woodwall050a"
CITY = "props_c17/"
YARD = "props_wasteland/"
SHOP = "props_lab/"
FIRE = "props_forest/"

# axis, outward sign, front face, centre on face, bottom, kind
CUTS = (
    ("x", 1, 168,112,56,"case"),
    ("x",-1,-168,112,50,"escape"),
    ("y", 1, 224, 84,24,"door"),
    ("y", 1, 224,-70,56,"case"),
    ("x", 1,  76,-68,24,"door"),
    ("x", 1,  76,-164,56,"case"),
    ("y",-1,-224,-20,56,"case"),
)


def p(a,b,h):
    return X+a,Y+b,Z+h


def tile(pitch):
    # Register V at the ridge, and point the lap downhill on all four
    # faces. Hammer's rotated axes point up on the two positive pitches.
    scale = -.1875*pitch.side
    centre = -20 if pitch.wing else 112
    v0 = -.8*centre+.6*pitch.side*pitch.peak
    offset = .8*(-Y if pitch.wing else -X)+.6*pitch.side*Z
    return Surface(CLAY,-.203125*pitch.side,scale,
                   sy=(-(v0+offset)/scale)%512,align=True,rotate=not pitch.wing)


def covering(m):
    for pitch,outline in roof():
        top = [p(*pitch.point(s,r)) for s,r in outline]
        soffit = [p(*pitch.point(s,r,-4)) for s,r in outline]
        edges = [[top[j-1],top[j],soffit[j],soffit[j-1]] for j in range(len(outline))]
        m.detail.append(m.polyhedron([top,soffit,*edges],
                        [tile(pitch),Surface(RAFTER,.22,.22,align=True,rotate=pitch.wing),
                         *[RAFTER]*len(edges)],12))
    m.finish()
    m.prop(path("keeper_eaves"),p(0,0,0),solid=0)
    # Old stove flue on the back of the living wing with a staggered
    # double course, two unfilled pots and no sky-lit plate down the bore.
    x,y = 52,-135
    for a,b,r,d,mat in ((24,269,13,15,BRICK),(269,274,15,17,SOOT),
                        (274,281,13,15,BRICK),(281,284,16,18,CONC)):
        m.trim(p(x-r,y-d,a),p(x+r,y+d,b),mat,8)
    for dy in (-7,7):
        m.trim(p(x-5,y+dy-5,284),p(x+5,y+dy+5,292),sides(SOOT,top=IRON),8)
    m.finish()


def shell(m):
    # Refer the worn plaster's lowest exposed brick to the floor datum,
    # with the same phase across every cut of the structural wall.
    def render(tex):
        if tex == BRICK:
            # Continue the exposed brick course around the west return.
            return BRICK
        return Surface(tex,.28125,.28125,sy=((Z+24)/.28125)%512)
    def ribbon(axis,start,stop,front,sign,coat):
        u,v = (X,Y) if axis == "x" else (Y,X)
        cuts = sorted((c+u-32,c+u+32,z+Z,z+Z+(HEAD if kind=="door" else 76))
                       for a,_,f,c,z,kind in CUTS if axis==a and f==front)
        lining = render(ROOM)
        inside = ("south" if sign>0 else "north") if axis=="x" else ("west" if sign>0 else "east")
        wall(m,axis,sorted((front+v,front+v-12*sign)),start+u,stop+u,
             Z+24,Z+158,sides(render(coat),**{inside:lining}),cuts)

    for l,a,r,b,deck in ((0,-168,224,168,TIMBER),(-224,-116,0,76,GRANITE)):
        m.structural(p(l,a,-25),p(r,b,24),sides(RUBBLE,top=deck,bottom=ND),10)
    ribbon("x",0,224,168,1,OUTSIDE)
    ribbon("x",0,224,-168,-1,WORN)
    ribbon("y",-156,156,224,1,OUTSIDE)
    ribbon("x",-224,0,76,1,WORN)
    ribbon("x",-224,0,-116,-1,BRICK)
    ribbon("y",-104,64,-224,-1,OUTSIDE)
    wall(m,"y",(X,X+12),Y-156,Y+156,Z+24,Z+158,
         sides(render(OUTSIDE),east=render(ROOM)),[(Y-12,Y+48,Z+24,Z+124)])
    # Continuous gable under each rake. The slopes meet the underside of
    # the roof at 158. The round vents have real recessed metal louvres.
    for a,angle,mat in ((156,0,OUTSIDE),(-168,180,WORN)):
        m.detail.append(m.prism("xz",[(X,Z+158),(X+112,Z+242),(X+224,Z+158)],
                                Y+a,Y+a+12,render(mat),12))
        m.prop(path("keeper_eye"),p(112,168 if not angle else -168,196),angle,solid=0)
    m.detail.append(m.prism("yz",[(Y-116,Z+158),(Y-20,Z+230),(Y+76,Z+158)],
                            X-224,X-212,render(OUTSIDE),12))
    m.prop(path("keeper_eye"),p(-224,-20,187),90,solid=0)
    # Finish the external entrance posts and masonry bed. End each
    # course at the walk-through openings rather than burying it in them.
    for x in (0,214):
        m.trim(p(x,168,24),p(x+10,170,151),BRICK,8)
    for a,b in ((-224,-214),(-14,-4)):
        m.trim(p(a,76,24),p(b,78,150),BRICK,8)
    for a,b in ((-168,-158),(158,168)):
        m.trim(p(224,a,24),p(226,b,150),BRICK,8)
    m.trim(p(0,168,151),p(224,171,158),SOOT,8)
    m.trim(p(-227,-116,151),p(-224,76,158),BRICK,8)
    m.finish()


def openings(m):
    for axis,sign,face,c,z,kind in CUTS:
        def at(along,offset,h):
            a,b = c+along,face+sign*offset
            return p(a,b,z+h) if axis=="x" else p(b,a,z+h)
        def bounds(l,a,u,r,b,h):
            return tuple(zip(*[sorted(v) for v in zip(at(l,a,u),at(r,b,h))]))
        angle = (0 if sign>0 else 180) if axis=="x" else (-90 if sign>0 else 90)
        m.prop(path("keeper_"+kind),at(0,0,0),angle,solid=0)
        # Put a narrow collision return in the real recess. A player can
        # crouch over the bare sill in back, including from the yard.
        top = HEAD if kind=="door" else 76
        for edge in (-32,28):
            m.trim(*bounds(edge,-9,0,edge+4,-2,top),CLIP,16)
        if kind=="door":
            # Mount a stock leaf on the outer stop. At the repair counter
            # it has been left open. The bed-sit has a closed yard door.
            # A fixed, unique hinge name lets RPM match it between cells.
            shop = axis == "x"
            # The idle animation carries the leaf along local +Y in game.
            # The bind pose in door01_left.vvd alone points along +X.
            m.prop(CITY+"door01_left",at(-HALF_LEAF if shop else HALF_LEAF,-1,HINGE),
                   angle-90,kind="door_rotating",name="kp_front" if shop else "kp_yard",
                   spawnflags=8192,hardware=1,skin=2 if shop else 1,speed=129,
                   spawnpos=2 if shop else 0,opendir=0,distance=90,returndelay=-1)
            continue
        m.trim(*bounds(-32,-12,0,32,0,6),CLIP,16)
        if kind=="escape":
            continue
        # Divide breakage at the transom. A shot below it leaves the
        # small light intact. Keep the glazing inside the wood rebates.
        pane = fit("glass/glasswindowbreak070a",512,512)
        mat = sides(north=pane,south=pane) if axis=="x" else sides(west=pane,east=pane)
        for low,high in ((6,52),(54,72)):
            lo,hi = bounds(-28,-6,low,28,-5,high)
            m.entity("func_breakable",at(0,-5.5,(low+high)*.5),
                     children=[m.brush(lo,hi,mat,8)],material=0,health=4,spawnflags=0,
                     ExplodeDamage=0,ExplodeRadius=0,renderamt=255,PerformanceMode=1)
    m.finish()


def steps(m):
    # The apron stops short of both walls and sits below the sill.
    for i in range(4):
        a = 161+14*i
        m.trim(p(-135,76 if i==0 else a-14,-8),p(-4,a,24-i*6),
               sides(RUBBLE,top=CURB),8)
        b = 270+14*i
        m.trim(p(224 if i==0 else b-14,32,-8),p(b,137,24-i*6),
               sides(BASE,top=CONC),8)
    m.finish()


def furnish(m):
    # The exchange table takes the dry end of the annex. Put its
    # receiver under the unbroken pitch, in reach of the fuse carrier.
    def move(model,x,y,z,yaw=0,pinned=False):
        m.prop(model,p(x,y,z),yaw,kind="physics",spawnflags=8 if pinned else 1,
               fademindist=1530,fademaxdist=1970)
    # The wall boards are fixed. The loose inspection tools can be picked
    # up separately from the stock meter and the bolted-down desk.
    move(YARD+"controlroom_desk001b",-137,-81,40.7,90,True)
    move(SHOP+"reciever01a",-146,-84,60.65,86,True)
    move(SHOP+"reciever01c",-123,-84,59.85,93,True)
    move(CITY+"furniturechair001a",-127,-46,44.1,-80)
    move(YARD+"controlroom_filecabinet002a",-43,-85,58.95,90,True)
    m.prop(path("keeper_exchange"),p(-149,-102,96),solid=0,
           fademindist=1110,fademaxdist=1400)
    m.prop(SHOP+"powerbox01a",p(-149,-89.8,96),90)
    m.prop(SHOP+"powerbox02a",p(-119,-96.4,91),90)
    move(SHOP+"desklamp01",-178,-83,66.6,14,True)
    m.lamp(p(-166,-79,68.6),(255,202,139),8,181)
    move(SHOP+"clipboard",-158,-70,57.67,-12)
    move(CITY+"tools_pliers01a",-101,-79,57.7,29)
    move(SHOP+"box01a",-38,-80,97.22,16)
    move("props_junk/plasticbucket001a",-190,21,30.37,9)
    # The stove is now centred on the eccentric pipe leaving the
    # boiler rather than on its outer casing.
    m.prop(FIRE+"furnace01",p(62.52,-93,24),90)
    m.prop(path("keeper_elbow"),p(52,-97.78,137.6),solid=0,
           fademindist=1210,fademaxdist=1580)
    move(CITY+"furniturebed001a",186,-105,42.45,90,True)
    # The six-bone ragdoll extends along local X at rest. Its animation
    # is rotated a quarter turn relative to the unposed VVD.
    m.prop(CITY+"furnituremattress001a",p(186,-105,38.12),90,kind="ragdoll",
           spawnflags=16384,StartAsleep=1)
    move(CITY+"furnitureshelf001a",23,100,67.3,0,True)
    # This prop only has its two uprights. Each slat rests on the
    # corresponding pair of factory brackets.
    for z in (45.12,61.86,79.33,96.08):
        move(CITY+"furnitureshelf001b",23.12,100,z,0,True)
    for j,colour in enumerate(("blue","bluelabel","graylabel01b","redlabel","greenlabel")):
        move(SHOP+"binder"+colour,23+(j%3)*.44,83.7+j*3.68,79.77)
    move(SHOP+"box01b",24,114,65.74,-13)
    move("props_junk/metal_paintcan001a",23,84,52.0,29)
    move(CITY+"furnituretable002a",114,134,42.35,90,True)
    move(CITY+"furniturechair001a",141,103,44.1,119)
    move(CITY+"metalpot001a",98,137,67.55,-59)
    move("props_junk/garbage_coffeemug001a",128,122,63.59,-117)
    move(CITY+"paper01",128,140,62.3,13)
    # A salvaged domestic lamp hangs from the centre truss.
    m.prop(CITY+"lamp_bell_on",p(106,90,129.3),solid=0)
    m.lamp(p(106,90,108),(252,212,161),56,275)
    m.prop(CITY+"furnitureradiator001a",p(205,-6,42.2),180,
           kind="physics",spawnflags=8)
    m.prop(path("keeper_valve"),p(205,-6,42.2),solid=0,
           fademindist=777,fademaxdist=995)
    m.entity("env_cubemap",p(-67,7,86),cubemapsize=0)
    m.entity("env_cubemap",p(115,21,92),cubemapsize=0)


def power(m,g):
    # Old feeder from the roadside poles to a ceramic bracket fixed
    # to the west gable. Keep the span above the chimney-sweep's way.
    m.prop(CITY+"utilitypolemount01a",p(-266,-71,148),90,solid=0)
    poles = [(-501,275),(-1514,371),(-2480,617),(-3422,1057)]
    for j,(a,b) in enumerate(poles):
        z = round(g.height(X+a,Y+b)-Z)-13
        m.prop(CITY+"utilitypole01a",p(a,b,z),0)
        for i,d in enumerate((-39,0,39)):
            name = f"kp_input{i}_"
            stop = j==len(poles)-1
            if j==0:
                m.entity("move_rope",p([-277.6,-264.25,-250.9][i],-71.25,179.55),
                         targetname=name+"post",NextKey=name+"0",Slack=40,Type=0,
                         Subdiv=3,RopeMaterial="cable/cable",Width=1.14,Collide=0)
            m.entity("keyframe_rope" if stop else "move_rope",
                     p(a+(5 if d else 0),b+d,z+(470 if d else 481)),targetname=name+str(j),
                     NextKey="" if stop else name+str(j+1),Slack=64,Type=0,
                     Subdiv=3,RopeMaterial="cable/cable",Width=1.14,Collide=0)
    # Sheet-metal isolators form a small bank beside the rear entrance.
    m.trim(p(250,-254,-13),p(402,-99,8),BASE,16)
    m.trim(p(254,-250,8),p(398,-103,12),CURB,16)
    m.prop("props_silo/transformer",p(318,-171,12),90)
    m.prop(path("keeper_leads"),p(318,-171,103.35),solid=0)
    m.prop(CITY+"powerbox_damaged",p(-243,-70,-3),180,solid=6)
    # Protect the transformer with the original utility panels. The
    # service opening faces east, accessible from the yard and the trees.
    # The editor pivot is offset 10.5 HU from the mesh centre.
    for a,b,yaw,size in (
            (293,-65.5,90,"c"), (392,-65.5,90,"b"),
            (293,-282.5,-90,"c"), (392,-282.5,-90,"b"),
            (239,-142,0,"c"), (239,-240,0,"b"),
            (416,-207,180,"c")):
        m.prop(YARD+"exterior_fence_notbarbed002"+size,p(a,b,72),yaw)
    m.trim(p(273,-73.5,58),p(313,-72,94),STEEL,8)
    m.entity("infodecal",p(293,-71.7,76),texture="decals/decalsigndanger001c")
    m.finish()


def maintenance_path(m,g):
    # The old walk bows towards the freight road and dies out among the
    # wheel ruts. End its first UV repeat at the original, feathered sheet.
    track = [(X+a,Y+b,r,s) for a,b,r,s in (
        (-183,567,-55,-8),(-162,451,-52,-17),(-112,352,-51,-22),
        (-78,274,-48,-12),(-70,197,-47,0))]
    g.wear(m,track[:2],"overlays/gravelpath01b",advance=hypot(21,116),fade=2320)
    g.wear(m,track[1:],"overlays/gravelpath01a",advance=118,fade=2450)
    # Only a scuffed strip on the less travelled way round the side.
    for a,b,w,h,mat in ((349,68,49,52,"dirtartifacts01a"),
                        (379,-14,56,46,"dirtartifacts02a"),
                        (199,-193,57,56,"leaves_ground03"),
                        (-226,141,78,49,"leaves_ground03"),
                        (-399,-18,64,71,"leaves_ground03")):
        g.wear(m,[(X+a,Y+b-h,w,0),(X+a,Y+b+h,w,0)],
               "overlays/"+mat,advance=2*h,fade=1770)


def garden(m,g):
    def clump(kind,*points):
        plant(m,g,kind,*[(X+a,Y+b,angle) for a,b,angle in points])
    # The hedge has crept back into the abandoned part of the yard.
    # Keep the front of the western room legible as seen from the bend.
    clump("lime",(410,172,13),(-491,-181,57))
    clump("old",(184,-397,67),(-555,838,305))
    clump("pear",(-682,-87,52),(575,323,79))
    clump("hazel",(-372,-26,174),(-308,-129,71),(-283,-184,43),
          (-189,-189,131),(478,-201,218),(384,261,96),(332,269,136),(317,249,21))
    clump("rose",(-337,84,1),(-269,96,58),(-201,140,150),(-230,90,133),
          (257,240,300),(218,226,36),(252,-31,82),(166,-226,212))
    clump("sedge",(-418,-58,313),(-432,99,9),(-311,31,117),(-279,62,162),
          (-185,109,156),(117,253,39),(42,191,15),(113,202,348),
          (63,-218,214),(213,-286,342),(272,-51,14),(253,-23,17),(232,193,186))
    clump("tuft",(-576,347,211),(-569,235,232),(-419,173,218),(-186,99,281),
          (-220,184,164),(-162,206,129),(-214,259,197),(13,216,146),(211,217,125),(306,163,12),(455,-61,314))
    clump("fern",(-344,-101,50),(-102,-184,317),(-116,-152,121),(321,-299,48),(-186,203,138))


def cottage(m,g):
    shell(m)
    openings(m)
    covering(m)
    steps(m)
    furnish(m)
    power(m,g)
    maintenance_path(m,g)
    garden(m,g)
    for a,b in ((-80,481),(-69,317),(-68,133),(-68,17),(65,18),(144,77),
                (263,85),(431,85),(339,387),(187,311),(-326,371),(-329,165)):
        h = 24 if (-116<=b<164 and -114<=a<271) else round(g.height(X+a,Y+b)-Z)
        m.node(*p(a,b,h+6))
