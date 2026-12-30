"""Stair C and the return gallery. Match the landing and rail module.

A 52-unit panel can be carried up the old stair and replaced separately.
Full spans are batched in the model so the court needs few draw calls.
The railings take their collision from continuous, non-rendering clips.
"""
from architecture import CLIP, ND, SKY, Surface, sides
from foundry import path
from railway import BRICK, CONC, IRON, LIME, STEEL, STONE, TIMBER, ZINC

GATE = -12


def guard(m,axis,x,y,length,z):
    """Full runs use the 52 HU interval. A few short infill panels
    close around the stair opening. Give each run one continuous clip.
    """
    if length<=0 or axis not in ("x","y"):
        raise ValueError((axis,length))
    def at(u,v,h):
        return (x+u,y+v,z+h) if axis=="x" else (x+v,y+u,z+h)
    remainder={0:(),12:((64,"well"),),26:((26,"half"),),44:((44,"end"),)}
    last=remainder.get(length%52)
    if last is None or (last and length<last[0][0]):
        raise ValueError(f"Unfilled railing {length}")
    runs=list(last)
    left=length-sum(s for s,_ in last)
    for span,model in ((208,"long"),(104,"short"),(52,"return")):
        count,left=divmod(left,span)
        runs.extend([(span,model)]*count)
    u=0
    for span,model in runs:
        m.prop(path("gantry_"+model),at(u,0,0),0 if axis=="x" else 90,solid=0)
        u+=span
    m.trim(at(0,-2.5,0),at(length,2.5,39),CLIP)


def turns(m,z,corners):
    for x,y in corners:
        m.prop(path("gantry_turn"),(x,y,z),solid=0)
        m.trim((x-5,y-5,z),(x+5,y+5,z+42),CLIP)


def handrails(m):
    # Ten risers in each flight. The tread and the ramp clip are made
    # in landing.flights, independently of the decorative ironwork.
    for x,z,sign,lines in ((-254,0,-1,(424,547)),(-434,80,1,(235,360))):
        end=x+180*sign
        for y in lines:
            m.prop(path("gantry_flight"),(x,y,z),180 if sign<0 else 0,solid=0)
            clip=[(x,z),(end,z+80),(end,z+123),(x,z+43)]
            m.detail.append(m.prism("xz",clip,y-2.52,y+2.52,CLIP,32))
    guard(m,"y",-642,235,312,80)
    guard(m,"x",-642,235,208,80)
    guard(m,"x",-642,547,208,80)
    # Close the well between the flights where they meet the half
    # landing. It is not possible to slip down beside the newels.
    guard(m,"y",-434,360,64,80)
    guard(m,"y",-250,360,220,160)
    # The washroom wall closes the other long edge of the well.
    guard(m,"x",-666,580,416,160)
    turns(m,80,((-642,235),(-642,547),(-434,360),(-434,424)))
    turns(m,160,((-250,360),(-250,580)))
    m.finish()


def arcade(m):
    # The back return steps in around the external stair. Both
    # flanks remain guarded right up to the first pitched rail.
    for axis,x,y,length in (("x",-496,-173,1508),("y",-496,-745,572),
                            ("x",-496,-745,1300),("y",804,-745,130),
                            ("y",1012,-615,442),("x",804,-615,44),("x",968,-615,44)):
        guard(m,axis,x,y,length,160)
    turns(m,160,((-496,-173),(-496,-745),(804,-745),(804,-615),
                 (1012,-173),(1012,-615),(848,-615),(968,-615)))
    for x in (848,968):
        m.prop(path("gantry_outside"),(x,-295,0),270,solid=0)
        clip=[(-295,0),(-615,160),(-615,199),(-295,39)]
        m.detail.append(m.prism("yz",clip,x-2.5,x+2.5,CLIP,32))
    m.finish()
    # Each pair of curved brackets follows a beam. No knee projects
    # into the light well, and none goes through a stair or a return.
    for x,y,angles in ((-489,-720,(0,90)),(-489,-450,(90,270)),(-489,-175,(0,270)),
                       (-255,-175,(0,180)),(128,-175,(0,180)),(383,-175,(0,180)),
                       (665,-175,(0,180)),(1005,-175,(180,270)),(1005,-435,(90,270)),
                       (1005,-720,(180,90)),(808,-720,(0,180)),(529,-720,(0,180)),
                       (183,-720,(0,180)),(-195,-720,(0,180))):
        p=(x,y,0)
        m.prop(path("gantry_column"),p,solid=0)
        m.trim((x-8,y-8,0),(x+8,y+8,35),CLIP)
        m.trim((x-5,y-5,35),(x+5,y+5,136),CLIP)
        for yaw in angles:
            m.prop(path("gantry_knee"),p,yaw,solid=0,
                   fademindist=926,fademaxdist=1376)
    m.finish()


def light_well(m,paint,wash,skirt):
    """Shaft between Stair C and the adjoining party wall.

    The casing, glazing and area cut sit inside a 24 HU reveal.
    The strip through the first floor must stay clear of the stair slab.
    """
    b,t=m.structural,m.trim
    # The edge of the main slab is already solid at both ends.
    b((-700,0,0),(-676,210,144),paint)
    b((-700,0,160),(-676,210,300),paint)
    b((-700,574,0),(-676,650,144),paint)
    mid=sides(BRICK,east=Surface(skirt.name,skirt.u,skirt.v,sy=80/skirt.v))
    b((-700,574,160),(-676,650,220),mid)
    b((-700,574,220),(-676,650,300),wash)
    b((-700,210,0),(-676,574,80),paint)
    b((-700,210,80),(-676,574,114),mid)
    b((-700,322,114),(-676,462,120),STONE)
    for l,r in ((210,322),(462,574)):
        b((-700,l,114),(-676,r,220),mid)
        b((-700,l,220),(-676,r,260),wash)
        t((-676,l,80),(-673,r,87),TIMBER)
    b((-700,210,260),(-676,574,300),wash)
    # The street wing rises above the ceiling of the playable floors.
    b((-700,234,324),(-676,550,512),BRICK,32)
    # Direct light only through the real skylight. The old hot water
    # pipes and washhouse extractor follow this narrow return.
    b((-960,234,32),(-700,550,48),CONC,32)
    b((-960,234,48),(-944,550,512),BRICK,32)
    b((-944,234,48),(-700,250,512),"plaster/plasterwall014a",32)
    b((-944,534,48),(-700,550,512),"plaster/plasterwall014a",32)
    b((-960,234,512),(-700,550,528),SKY,64)
    for z in (154,312,467):
        t((-944,250,z),(-936,534,z+7),LIME)
    # Two brick piers over the visible height. A single old extractor
    # breathes across the well below the roof line.
    for y in (282,499):
        t((-944,y-13,48),(-925,y+13,512),BRICK,32)
    t((-944,374,182),(-940,426,234),STEEL)
    m.prop("props_junk/vent001",(-937.65,400,208),kind="dynamic_override",solid=0,
           DisableBoneFollowers=1)
    for z in (488,232):
        m.prop("props_rooftop/gutter_pipe_"+str(256 if z==488 else 128),
               (-931,321,z),90,solid=0)
    for z in (112,229,476):
        t((-944,318,z),(-929,324,z+3),IRON)
    m.prop("props_rooftop/gutter_drain001",(-931,321,104),90,solid=0)
    m.prop("props_c17/gaspipes001a",(-933,437,298),solid=0)
    t((-944,250,494),(-918,534,502),STONE)
    t((-944,250,502),(-914,534,507),ZINC)
    t((-676,311,114),(-668,473,120),STONE)
    t((-676,309,120),(-672,475,123),LIME)
    t((-676,210,288),(-670,574,295),LIME)
    m.prop(path("gantry_light"),(-685,392,120),90,solid=0)
    pane=m.brush((-690,322,120),(-688,462,260),
                 sides(ND,east=Surface("glass/glasswindowbreak070a",.31,.31)))
    m.entity("func_brush",children=[pane],solidity=2,spawnflags=2)
    cut=m.brush((-697,322,120),(-695,462,260),"tools/toolsareaportal")
    m.entity("func_areaportal",targetname="stair_light",PortalVersion=1,StartOpen=1,children=[cut])
    m.finish()


def fanlight(m):
    """The entrance cut is x=-74..50, y=-24..0, z=160..275."""
    m.prop(path("gantry_fan"),(GATE,-12,160),solid=0)
    t=m.trim
    for a in (-74,42):
        t((a,-24,160),(a+8,0,246),CLIP)
    glass=m.brush((-66,-19,246),(42,-18,275),
                  sides(ND,north=Surface("glass/glasswindowbreak070a",.18,.18)))
    m.entity("func_brush",children=[glass],solidity=2,spawnflags=2)
    # The sill has worn away across the middle. A flush strip on the
    # gallery side still covers the joint in the terrazzo.
    t((-66,-20,160),(42,-9,160.53),STEEL)
    m.finish()
