"""North freight siding, where relocation coaches replaced the stone wagons.

The player reaches the rail bed at y=-3936. The broad cut keeps an open
centre line. Above the west retaining wall, a dead screen operator's walk
lets a careful traveller survey both the passing loop and the landing.
"""
from architecture import CLIP, fit, sides, vec, wall
from foundry import path
from quarry_drawing import (SHAFT, SHOES, SOLE, INTAKE, YAW, BAYS,
                            SPANS, BAY_LEG, TRUSS_DEPTH, station, seat)
from railway import BASE, CONC, GRANITE, STEEL, IRON, ZINC

SOOT = "brick/brickwall044a"
PAINT = "plaster/plasterwall048d"
CITY = "props_c17/"
YARD = "props_wasteland/"
FOREST = "props_forest/"
CAB = (11788,-2600,604)
LADDER = (11829,-2698,354)
DECK = (11792,-2672,604)
# A contact hull only on the uprights. Do not block the space under
# either trestle or use the hull of the entire steel arcade as a wall.
BLOCK = "tools/toolsblockbullets"


def unloader(m,g):
    x,y=SHAFT
    for side in (-1,1):
        for end in (-1,1):
            u,v=x+side*SHOES[0],y+end*SHOES[1]
            m.trim((u-19,v-21,115),(u+19,v+21,SOLE-5),BASE)
            m.trim((u-17,v-19,SOLE-5),(u+17,v+19,SOLE),CONC)
            m.prop(path("quarry_standard"),(u,v,SOLE))
    for key in ("quarry_hopper","quarry_head"):
        m.prop(path(key),(x,y,SOLE))
    m.finish()
    for j in range(BAYS):
        m.prop(path("quarry_span"),station(j),YAW)
    m.prop(path("quarry_tail"),INTAKE,solid=0)
    # Surveyed piers. Both bearing plates share an elevation, while
    # the foundations descend different distances on the uphill side.
    for name,(j,h) in zip(("low","high"),SPANS):
        def rect(side,a,b):
            return [station(j,s,side*BAY_LEG+t)[:2]
                    for s,t in ((-a,-b),(a,-b),(a,b),(-a,b))]
        for side in (-1,1):
            u,v,z=seat(j,h,side)
            m.detail.append(m.prism("xy",rect(side,23,24),
                                     int(g.height(u,v))-54,z-8,BASE))
            m.detail.append(m.prism("xy",rect(side,20,21),z-8,z,CONC))
            m.detail.append(m.prism("xy",rect(side,7,8),z,z+h-19,BLOCK))
        origin=station(j,z=-h-TRUSS_DEPTH)
        m.prop(path("quarry_bent_"+name),origin,YAW,solid=0)
        m.finish()


def gallery(m):
    _,y,h=CAB
    # A pressed-steel walkway and the stock two-part handrail. Leave
    # a 64 HU interruption for the dismount and sightline to the road.
    m.trim(DECK[:2]+(600,),(12056,y,h),sides(IRON,top=STEEL))
    m.prop(path("quarry_deck"),(11924,y,h),solid=0)
    for a,b,yaw,length in ((11796,-2636,0,"small"),(12052,-2636,180,"small"),
                           (11924,-2668,90,"large"),(12020,-2668,90,"small")):
        m.prop(FOREST+"railing_"+length,(a,b,h),yaw)
    # The rung models do not provide locomotion. Put the hull centre
    # clear of the edge of the walk, aligned with the curved handholds.
    a,b,_=LADDER
    for level in (346,474):
        m.prop(CITY+"metalladder002",(a,-2672,level),-90,solid=0)
    m.entity("func_useableladder",LADDER,point1=vec(LADDER),point0=vec((a,b,h+2)),
             targetname="ore_screen_ladder",angles="0 -90 0")
    for at in ((a,-2741,356),(a,-2632,h+4)):
        m.entity("info_ladder_dismount",at)
    m.finish()


def booth(m):
    x,y,h=CAB
    far,back=x+272,y+240
    # The stone foot is buried on the hillside. Downhill the toothed
    # inspection bays and the feet of the cantilevers are visible.
    m.structural((x,y,286),(far,back,423),BASE,24)
    m.structural((x,y,423),(far,back,h-13),SOOT)
    m.structural((x-2,y,h-13),(far+2,back,h),sides(CONC,top=GRANITE))
    for u in (x,x+132,far-13):
        m.trim((u,y-8,316),(u+13,y,580),CONC)
    for v in (y,back-12):
        m.trim((x-8,v,322),(x,v+12,582),CONC)
        m.trim((far,v,322),(far+8,v+12,582),CONC)
    # Old high vents set back in the dark brick below the walkway.
    for u in (11856,11985):
        m.prop("props_silo/wall_vent",(u,y,464),-90,solid=0,
               fademindist=1760,fademaxdist=2130)
    m.finish()
    bottom,head=h+37,h+101
    # Long band of openings. The front bay is a doorway looking
    # straight across the slatted barrier to the stone receiving pit.
    wall(m,"x",(y,y+12),x,far,h,732,sides(SOOT,north=PAINT),
         ((11807,11883,h,h+110),(11903,12031,bottom,head)))
    wall(m,"x",(back-12,back),x,far,h,732,sides(SOOT,south=PAINT),
         ((11860,11988,bottom,head),))
    wall(m,"y",(x,x+12),y+12,back-12,h,732,sides(SOOT,east=PAINT))
    wall(m,"y",(far-12,far),y+12,back-12,h,732,sides(SOOT,west=PAINT),
         ((-2544,-2416,bottom,head),))
    for at,yaw in (((11967,y,bottom),180),((11924,back,bottom),0),
                   ((far,-2480,bottom),-90)):
        m.prop(path("quarry_sash"),at,yaw,solid=0)
    # Only the high strip of wired glass remains. The lower lights
    # give a view of the haulage line through real openings in the wall.
    for a,b,axis in ((11967,y+5,"x"),(11924,back-5,"x"),(-2480,far-5,"y")):
        pane=fit("glass/glasswindow007a")
        side=axis=="x"
        mat=sides(north=pane,south=pane) if side else sides(east=pane,west=pane)
        def p(u,v,z):
            return (a+u,b+v,z) if side else (b+v,a+u,z)
        lo,hi=p(-60,-.5,bottom+38),p(60,.5,head-4)
        m.entity("func_breakable",p(0,0,bottom+49),material=0,health=4,
                 children=[m.brush(lo,hi,mat,8)],renderamt=255,PerformanceMode=1)
        m.trim(p(-64,-4,bottom),p(64,4,head),CLIP)
    # Door stop and painted lintel. The worn frame is set into the wall
    # ends rather than laid over a coplanar face.
    for u in (11807,11879):
        m.trim((u,y-1,h),(u+4,y+13,h+106),IRON,8)
    m.trim((11807,y-1,h+106),(11883,y+13,h+110),IRON,8)
    m.finish()
    m.structural((x,y,732),(far,back,738),sides(CONC,bottom=ZINC))
    m.detail.append(m.prism("yz",[(y,738),(back,738),(y+120,793)],x,far,ZINC))
    m.prop(path("quarry_roof"),(11924,-2480,738),solid=0)
    m.finish()
    m.entity("env_cubemap",(11908,-2493,h+61),cubemapsize=0)
    gallery(m)


def dispatch(m):
    # The desk faces the loader. There is standing room on its left
    # to sight along the belt, and a route behind the operator's chair.
    def fitting(name,x,y,z,yaw,fixed=False):
        m.prop(name,(x,y,604+z),yaw,kind="physics",spawnflags=8 if fixed else 1,
               fademindist=1395,fademaxdist=1790)
    fitting(YARD+"controlroom_desk001a",12022,-2497,16.7,180,True)
    fitting(YARD+"controlroom_chair001a",11963,-2463,19.97,-23)
    fitting(YARD+"controlroom_storagecloset001b",11819,-2412,43.58,0,True)
    fitting(YARD+"controlroom_storagecloset001a",11819,-2466,43.58,0,True)
    fitting("props_lab/monitor02",12022,-2462,33.71,163,True)
    fitting("props_lab/clipboard",12017,-2511,34.07,76,True)
    fitting(CITY+"tools_wrench01a",12024,-2543,34.1,8)
    m.prop(CITY+"light_cagelight01_off",(11896,-2600,702),-90,solid=0)
    m.prop(CITY+"light_cagelight02_off",(11800,-2551,712),0,solid=0)
    m.prop(FOREST+"floodlight",(12060,-2572,724),solid=0)


def freight_air(m):
    # Wind in the cut reaches the window with a rattle of loose sheet
    # metal at the intake. Keep these three sources in the same order
    # in both scenes so crossing the threshold never moves a sound.
    for name,p in (("ore_drum",(12074,-2480,526)),
                   ("ore_gate",(13764,-3344,371)),
                   ("ore_roof",(11903,-2439,729))):
        m.entity("info_target",p,targetname=name)
    for at,radius,name in (
            ((11723,-3698,304),2520,"siding"),
            ((13308,-3934,249),1880,"siding"),
            ((11917,-2694,667),915,"siding"),
            ((11886,-2503,665),185,"screen_house"),
            ((11988,-2467,665),148,"screen_house")):
        m.entity("env_soundscape",at,soundscape="c27."+name,radius=radius,
                 position0="ore_drum",position1="ore_gate",position2="ore_roof")


def plant_works(m,g):
    unloader(m,g)
    booth(m)
    dispatch(m)
    freight_air(m)
    m.entity("env_cubemap",(13336,-3944,212),cubemapsize=0)
