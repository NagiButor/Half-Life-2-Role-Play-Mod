"""Stair C and the return gallery. Match the landing and rail module.

A 52-unit panel can be carried up the old stair and replaced separately.
Full spans are batched in the model so the court needs few draw calls.
The railings take their collision from continuous, non-rendering clips.
"""
from architecture import CARDINAL, CLIP, ND, SKY, Surface, fitted_panel, sides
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


def room(e, index, level):
    """What is behind each bay, seen clockwise from its left corner.

    The rear wall has two heavy chimney breasts. The first floor serves
    the two flats from the gallery, the next from paired covered landings,
    and the attic has smaller curved balconies. No access through a pane.
    """
    face = e.face
    if face == "north":
        if index in (1, 9):
            return "001a", None
        if level == 0 and index in (4, 7):
            return "001a", None  # boiler cupboards
        if level == 1 and index == 5:
            return "001a", None  # household notices
        if index in (3, 7) and level:
            return "001a", ("door" if level < 3 else "french")
        if index in (4, 8):
            return "001d", "frost"
        if (level, index) in ((1, 6), (2, 2), (3, 0)):
            return "001c", "blind"
        if (level, index) in ((2, 6), (1, 0)):
            return "001g", "single"  # old curtains
        return "001c", "single"
    if face == "east" and level == 0 and index in (1, 3):
        return "002b", None  # gas service and the old painted message
    if face == "east" and level == 2 and index == 2:
        return "002k", "single"
    narrow = (0, 3, 8) if face == "south" else (1, 3)
    if index in narrow:
        cover = ((face, level, index) in {("east", 1, 1), ("west", 2, 3),
                                          ("west", 0, 1), ("south", 3, 8)})
        return "002e", ("blind" if cover else "single")
    if (face, level, index) in {("east", 2, 4), ("west", 0, 4), ("south", 3, 4)}:
        return "002g", "paired"
    if (face, level, index) in {("west", 3, 0), ("east", 1, 0), ("south", 2, 1)}:
        return "002f", "paired"
    return "002c", "paired"


def kitchen(e, centre, floor):
    """Closed service doors. The brick wall is the backstop. The stock
    panel, glass and frame each have their own contact plane.
    """
    # 048b and 037a are see-through. These closed flats have no room
    # behind the leaf. Use the solid door and crop the frosted upper
    # pane of 026a, leaving the four divisions to the model.
    leaf = "wood/wooddoor048a"
    light = Surface("glass/glasswindow026a", sx=15, sy=27,
                    fit=(98, 44), period=(128, 256))
    # Work to whole Hammer units, centred on a shared jamb.
    a, b = centre-25, centre+25
    e.band(a, b, 2, 3, floor+4, floor+108, e.front(fitted_panel(leaf), TIMBER), 8)
    e.band(a, b, 2, 3, floor+108, floor+132,
           e.front(light, TIMBER), 8)
    e.m.prop(path("gantry_door"), e.p(centre, 2.93, floor), 180, solid=0)


def rain_stack(e, u, highest):
    """Slip a cast shoe over the last joint, above a real outlet."""
    m, at = e.m, e.p
    yaw = (CARDINAL.index(e.face)+1)*90 % 360
    z = highest-4
    while z >= 256:
        m.prop("props_rooftop/gutter_pipe_256", at(u, 11, z), yaw, solid=0)
        for drop in (44, 181):
            e.band(u-2, u+2, 2, 14, z-drop, z-drop+3, IRON)
        z -= 256
    if z >= 112:
        z -= 96
        m.prop(path("bank_shoe"), at(u, 11, z), yaw, solid=0)
        for h in (z+7, z+75):
            e.band(u-2, u+2, 2, 12, h-1, h+2, IRON)
    if not 16 <= z <= 28:
        raise ValueError(f"Missing downpipe section at {e.face} {u}")
    m.prop("props_rooftop/gutter_drain001", at(u, 11, z), yaw, solid=0)


def inhabited(e, n, bays, storeys, backing, base):
    """One repeat per dwelling. Preserve the 160 HU vertical projection
    at the short top floor and above the canteen, so the sills register.
    """
    m, at = e.m, e.p
    yaw = (CARDINAL.index(e.face)+1)*90 % 360
    highest = 788 if storeys == 5 else 632
    lower = 324 if e.face == "south" else 0
    edges = [round(j*n/bays) for j in range(bays+1)]
    centres = [round((l+r)/2) for l,r in zip(edges, edges[1:])]
    for level in range(lower//160, storeys):
        h = level*160
        a, z = max(h, lower), min(h+160, highest)
        # Keep one datum even in the shorter storey under the eaves.
        sill = h
        gaps = []
        for j, (l, r, c) in enumerate(zip(edges, edges[1:], centres)):
            code, key = room(e, j, level)
            surface = Surface("building_template/courtyard_template"+code,
                              sy=(sill+160-z)*3.2, fit=(512, (z-a)*3.2), period=(512, 512))
            e.band(l, r, 0, 2, a, z, e.front(surface, backing), 24)
            if key == "door":
                kitchen(e, c, h)
                gaps.append((c-29, c+29))
            elif key == "french":
                m.prop(path("bank_balcony"), at(c, 5.8, h), yaw, solid=0)
                m.prop(path("bank_casement"), at(c, 6.8, h), yaw, solid=0)
            elif key:
                m.prop(path("gantry_"+key), at((l+r)/2, 2.10, sill), yaw, solid=0)
        if level:
            x = 0
            for start, end in gaps:
                e.band(x, start, 2, 6, a+2, a+9, LIME, 32)
                x = end
            e.band(x, n, 2, 6, a+2, a+9, LIME, 32)
    if e.face != "south":
        e.band(0, n, 2, 8, 0, 25, base)
    if e.face == "north":
        # Double landings serve two pairs. The ends clear both flues.
        for i in (3, 7):
            m.prop(path("gantry_verandah"), at(edges[i+1], 2.1, 320), yaw, solid=0)
    stacks = {"north": (edges[1], edges[-2]), "south": (207, 1635)}
    for centre in stacks.get(e.face, (edges[2],)):
        rain_stack(e, centre, highest)
