"""The two windows of the Baltic. All positions derive from the doors.

A ray leaving the lunch room goes through a real, portal-bounded piece
of street. Keep the nearest tree, bridge, railings and the three facing
frontages at their survey depth. Only static silhouettes cross this line.
Water, residents, pickups, triggers and the playable quay stay in Nine.
"""
from architecture import Surface, ND, SKY, sides, fit, fitted_panel
from doorways import atlas
from facades import Elevation, bay, TIN, PITCH, COPPER
from foundry import path
from hall import head, segment
from railway import (CORNICE, LIME, ASHLAR, STONE, BRICK, IRON, STEEL, GRANITE,
                     TRIM, RUBBLE, NEUTRAL)
from nine import (BANK, FOOTWAY, SETS, SOOT, RED, CITY, POST, BRIDGE, stack)

WINDOWS=(564,940)
BOTTOM,TOP=27,119


def offset():
    anchor=atlas()["links"]["d_canteen"]["anchors"]
    a,b=anchor["landing"]
    x,y=anchor["nine"]
    return a-x,b-y,-FOOTWAY


def openings(m,plaster,glaze):
    """The thickness of the return into the stair court is 24 HU.
    Leave the pier over the door and the full heads structural.
    """
    b,t=m.structural,m.trim
    tiling=sides(plaster,south=glaze)
    edge=[433,*(j for p in WINDOWS for j in (p-78,p+78)),1200]
    for x0,x1 in zip(edge[::2],edge[1::2]):
        b((x0,650,0),(x1,674,96),tiling)
        b((x0,650,96),(x1,674,144),plaster)
    for c in WINDOWS:
        l,r=c-78,c+78
        b((l,650,0),(r,674,BOTTOM),tiling)
        b((l,650,TOP),(r,674,144),plaster)
        pane=m.brush((l,636,BOTTOM),(r,637.5,TOP),
                     sides(ND,north=Surface("glass/glasswindowbreak070a",.31,.31)))
        m.entity("func_brush",children=[pane],solidity=2,spawnflags=2)
        # Coplanar cuts between the same two areas are convex-merged
        # by VBSP, opening the whole central pier to rendering.
        depth=657 if c==WINDOWS[0] else 670
        portal=m.brush((l,depth,BOTTOM),(r,depth+2,TOP),"tools/toolsareaportal")
        m.entity("func_areaportal",targetname=f"baltic_view_{c}",PortalVersion=1,
                 StartOpen=1,children=[portal])
        # The wall steps out around the display window. Close the
        # two cheeks and the spandrel behind the steel opening light.
        t((l-6,630,BOTTOM-4),(r+6,650,BOTTOM),STONE)
        t((l,630,TOP),(r,650,TOP+7),STEEL)
        t((l,631,TOP+7),(r,650,TOP+11),TRIM)
        for a in (l-6,r):
            t((a,632,BOTTOM),(a+6,650,TOP+7),STEEL)
            t((a+.5,631,32),(a+5.5,632,TOP-3),TRIM)
        for x in (l+2,c-26,c+26,r-2):
            t((x-1.74,632,BOTTOM),(x+1.74,645,TOP),IRON)
        for z,h in ((BOTTOM,3),(94,3),(TOP-4,4)):
            t((l,631,z),(r,646,z+h),STEEL)
        # A cill under the plane of glass. Extend down to the
        # tiled plinth so a crouched player cannot see into a void.
        t((l,634,0),(r,650,BOTTOM-4),tiling)
        t((l,631,TOP+11),(r,650,144),plaster)
        m.prop(CITY+"awning001a",(c,654,122),90,solid=0)
    m.finish()


def inspect_canteen(bsp):
    """Both windows must isolate the same street, with the door pier intact."""
    import re
    from foundry import inspect_openings

    reveals = {f"baltic_view_{c}": (c-78, c+78, BOTTOM, TOP) for c in WINDOWS}
    windows = {}
    for block in bytes(bsp.read(0)).decode("latin1").split("}"):
        e = dict(re.findall(r'"([^"]*)"\s*"([^"]*)"', block))
        if e.get("classname") != "func_areaportal":
            continue
        name = e.get("targetname")
        if name not in reveals:
            continue
        number = int(e.get("portalnumber", 0))
        if number <= 0 or number in windows or e.get("StartOpen") != "1":
            raise ValueError(f"Invalid canteen portal {name}")
        windows[number] = name
    if sorted(windows.values()) != sorted(reveals):
        raise ValueError("Missing or duplicate canteen portal")
    return inspect_openings(bsp, windows, reveals, 650, 674)


def street_view(m):
    dx,dy,dz=offset()
    def p(x,y,z):
        return x+dx,y+dy,z+dz
    b,t=m.structural,m.trim
    curb=BANK+dz
    # The first wall closes the silhouette over the occupied floors.
    # The walk and water are not connected to the navigation graph.
    west,east,front,far,top=-1640,2780,674,3872,1328
    b((west,front,-80),(east,far,-53),SOOT,64)
    b((west,front,-53),(east,dy-480,curb),
      sides(BRICK,top=Surface(SETS,.31,.31,sx=(-dx/.31)%512,sy=(dy/.31)%512)),32)
    b((west,dy+480,-53),(east,far,curb),GRANITE,48)
    b((west,front-20,-80),(-700,front,top),SKY,64)
    b((1200,front-20,-80),(east,front,top),SKY,64)
    b((-700,front-20,-80),(1200,front,-32),BRICK,64)
    b((-700,front-20,324),(1200,front,722),BRICK,64)
    b((-700,front-20,722),(1200,front,top),SKY,64)
    b((west-16,front,-80),(west,far,top),SKY,64)
    b((east,front,-80),(east+16,far,top),SKY,64)
    b((west,far,-80),(east,far+16,top),SKY,64)
    b((west,front,top),(east,far,top+16),SKY,64)
    # Near foreground. Never duplicate the cart, case or bicycle,
    # which the player can move. The long bench stays in both maps.
    paving=Surface("concrete/concretefloor015a",.265625,.265625,
                   sx=(16-dx/.265625)%512,sy=(134+dy/.265625)%512)
    t((west,front,curb),(east,dy-1175,0),sides(GRANITE,top=paving))
    t((west,dy-1175,curb),(east,dy-1164,.5),GRANITE)
    m.prop(CITY+"bench01a",(412+dx,690,19.45),90,kind="dynamic_override",solid=0,
           DisableBoneFollowers=1)
    m.prop(POST+"trashcan_indoor001b",(483+dx,695,20.02),-17,solid=0)
    # The elbow to the right of the first window is the only part
    # of the downpipes in front of the glass. The others are behind
    # the kitchen gable or the head of the opening.
    m.prop(path("bank_shoe"),p(87,-1384,23),180,solid=0)
    m.prop("props_rooftop/gutter_drain001",p(87,-1384,23),180,solid=0)
    m.prop("props_vehicles/van001a_nodoor",p(782,-1062,BANK+34.15),88,solid=0)
    m.prop("props_vehicles/car002b",p(-1683,-952,BANK+30.17),171,solid=0)
    for x,tree,angle in ((-1560,"01a",54),(-776,"03a",-93),(-102,"01a",194),
                         (1244,"01a",21),(1768,"03a",138)):
        t(p(x-55,-804,BANK),p(x+55,-694,BANK+3),"nature/gravelfloor004a")
        for a in (-58,58):
            t(p(x+a-4,-811,BANK),p(x+a+4,-687,BANK+7),GRANITE)
            t(p(x-54,-753+a,BANK),p(x+54,-745+a,BANK+7),GRANITE)
        m.prop("props_foliage/tree_deciduous_"+tree,p(x,-749,BANK+2),angle,solid=0)
    for x,y,model,rot in ((-119,-716,"bush2",77),(-72,-762,"ferns02",19),
                          (1224,-775,"grass3",121),(1259,-720,"grass_cluster01",6)):
        m.prop("props_foliage/"+model,p(x,y,BANK+2.86),rot,solid=0,disableshadows=1)
    for a,bx in ((-2090,-658),(-425,259),(625,2022)):
        t(p(a,-875,BANK),p(bx,-861,BANK+1),"concrete/concretefloor039b")
    for x,y,angle in ((-1249,-608,0),(937,-676,0),(-1225,606,180),(-401,661,180)):
        m.prop(CITY+"lamppost03a_on",p(x,y,BANK),angle,solid=0)
    m.finish()
    # Retain the truss silhouette above the coping. Nothing under
    # the bridge can be seen from a standing or seated eye here.
    for y,runs in ((-497,((-2132,-997),(-831,322),(556,842),(1001,2132))),
                   (497,((-2132,-1006),(-853,322),(556,1261),(1404,2132)))):
        guard_at(m,y+dy,[(a+dx,h+dx) for a,h in runs],curb)
    t(p(BRIDGE-104,-480,BANK-8),p(BRIDGE+104,480,BANK),IRON)
    for s in (-1,1):
        x=BRIDGE+99*s
        t(p(x-3,-461,BANK),p(x+3,461,BANK+4),IRON)
        for j in range(14):
            m.prop(POST+"handrail_64decoration001a",p(x,-429+66*j,BANK+22.91),solid=0)
        for y in (-473,473):
            t(p(x-12,y-12,BANK),p(x+12,y+12,BANK+40),ASHLAR)
        m.prop(path("water_crook"),p(x,s*473,BANK+40),180 if s>0 else 0,solid=0)
        m.prop(CITY+"light_industrialbell01_on",p(x,s*473,140),solid=0)
        m.lamp(p(x,473*s,111),NEUTRAL,133,321)
    m.finish()
    opposite_bank(m,p)
    m.entity("env_fog_controller",(722,846,172),fogenable=1,fogstart=883,fogend=5340,
             fogmaxdensity=.53,fogcolor="153 174 186",fogcolor2="202 207 205",
             use_angles=1,angles="0 142 0",farz=6896,spawnflags=1)


def guard_at(m,y,runs,h):
    from civic import rail
    for a,b in runs:
        rail(m,"x",a,b,y,h,posts=max(2,1+(b-a)//104),color=STEEL,wood=False)
    m.finish()


def opposite_bank(m,p):
    """The far side is 2,000 to 3,000 units from the two openings.
    Keep the top lines, arch silhouette and actual bays. The working
    substation, boiler room, bath counter and their contents are omitted.
    """
    t=m.trim
    def mass(x0,x1,y0,y1,z0,z1,mat):
        t(p(x0,y0,z0),p(x1,y1,z1),mat,48)
    # Stone baths, including the five iron eyebrows and timber frames.
    left,y=-1232,1299
    mass(left,-312,y,1701,BANK,333,"plaster/plasterwall036a")
    e=Elevation(m,p(left,y,BANK),"south")
    e.pitch(0,920,-405,0,381,122,174,TIN,end=156)
    e.stack(592,-253,463,width=74,length=52,height=101)
    for i in range(5):
        u=92+184*i
        m.prop(path("quay_brow"),e.p(u,7,0),solid=0)
        if i!=2:
            m.prop(path("quay_screen"),e.p(u,7,0),solid=0)
        else:
            e.band(u-67,u+67,0,14,0,111,e.front(fitted_panel("metal/metaldoor005a")),32)
    for i in range(6):
        e.band(i*184-10,i*184+10,0,22,0,385,RUBBLE,48)
    e.band(-9,929,0,28,370,390,STONE,48)
    for level in (147,221):
        e.band(0,920,0,9,level,level+6,LIME,48)
    # The converter's arch is the first thing visible through the door
    # lamps. Align the spring to the crossing on the station bank.
    x,y,z=p(0,1270,0)
    for a,c in ((-312,-180),(180,312)):
        mass(a,c,1270,1680,BANK,168,BRICK)
    mass(-312,312,1270,1748,168,357,RED)
    mass(-180,180,1666,1748,BANK,168,"metal/metaldoor032a")
    head(m,x,y,180,1,base=z+78,rise=66,width=18,outside=True,body=RED)
    for i in range(12):
        a,b=(segment(x,z+78,180,66,j,12) for j in (i,i+1))
        m.detail.append(m.prism("xz",(a,b,(b[0],z+168),(a[0],z+168)),y+19,y+372,BRICK,48))
    e=Elevation(m,p(0,1270,0),"south")
    for u in (-226,-76,76,226):
        e.band(u-60,u+60,0,6,196,328,e.front(fit("brick/brickwall014b"),RED),48)
    e.band(-318,318,0,19,337,349,ASHLAR,48)
    e.band(-321,321,0,24,349,357,STONE,48)
    e.pitch(-320,320,-503,22,357,108,175,COPPER,end=143)
    m.finish()
    # Boiler house. Leave its service frontage in shade.
    mass(312,630,1199,1656,BANK,353,BRICK)
    mass(630,1092,682,1485,BANK,272,RED)
    mass(630,1092,1485,1656,BANK,488,RED)
    mass(1092,1848,682,1656,BANK,365,SOOT)
    for u in (715,859,1003):
        mass(u-63,u+63,676,682,140,251,sides(RED,south=bay("011c")))
    for j in range(5):
        u=1166+152*j
        for lo,hi,face in ((8,222,"011d"),(248,347,"011c")):
            mass(u-64,u+64,675,682,lo,hi,sides(SOOT,south=bay(face)))
        mass(u-84,u-68,662,682,BANK,355,BRICK)
    mass(630,1092,656,682,109,128,CORNICE)
    mass(645,870,674,682,-13,86,sides(RED,south=fit("brick/brickwall014b",repeats=2)))
    mass(900,1036,671,682,BANK,87,sides(STEEL,south=fitted_panel("metal/metaldoor001a")))
    mass(872,1064,574,682,103,109,STEEL)
    Elevation(m,p(630,682,0),"south").pitch(-12,467,-803,31,272,106,148,PITCH)
    Elevation(m,p(1092,682,0),"south").pitch(-20,779,-995,36,372,131,208,TIN,end=57)
    stack(m,*p(846,1563,456))
    for edge,sign in ((-2136,-1),(2136,1)):
        a,b=sorted((edge,edge+sign*40))
        mass(a,b,-1320,1640,BANK,74,BRICK)
        mass(a,b,-1320,1640,74,92,ASHLAR)
    # End elevations turn back along the two bridges, instead of
    # continuing the brick of the pumping station along the horizon.
    for a,b,y in ((-2133,-1232,948),(1848,2133,933)):
        mass(a,b,y,1556,BANK,571,RED)
        for j,code in enumerate(("002c","002b","002l","002l")):
            z=BANK+j*152
            mass(a,b,y-8,y,z,z+152,sides(RED,south=bay(code,nx=6 if a<0 else 2)))
        mass(a,b,y-16,y,560,575,ASHLAR)
    m.finish()
