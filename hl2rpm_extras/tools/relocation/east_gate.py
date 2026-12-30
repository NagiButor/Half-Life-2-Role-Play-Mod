"""East inspection lanes. Pedestrians queue at their own shutter. The foot lane is on +X, the road gate is
on axis, and the civilian return on -X leads back out under the power line.
"""
from architecture import CLIP, fit, sides
from east_fields import GATE, RAIL, SOUTH
from railway import STEEL, IRON, SLABS, CURB, CONC, BASE, PUBLIC

CP = "props_combine/"
CITY = "props_c17/"
VEHICLE = "props_vehicles/"
ARMOUR = "metal/metalcombine002"
PLATE = "metal/metalcombine001"
Y = -12536
SLAB = 64
# The reference for each stock sliding unit is 26 units above the floor,
# including the buried portion. The neighbouring sections fit on a 128 grid.
PIVOT = SLAB+26


def perimeter(m,g):
    # The steel blades stand in earth, not on a visible rectangular wall.
    # The centre gives way to an old railway exit narrowed by a steel iris.
    # Place one corner block on each side of the approach.
    x,y = GATE,-13224
    for i in range(-13,14):
        if not i:
            continue
        u = x+i*1024
        h = min(round(g.height(u+t,y)) for t in (-458,-253,0,253,458))
        variant = 3 if i in (-7,4,10) else 2 if i in (-4,2,8) else 1
        m.prop(CP+f"combineinnerwallcluster1024_00{variant}a",(u,y,h+306+(i%3)*44),90)
        # The blades are separate models. A buried spine keeps the
        # lower gaps closed where the land falls away between them.
        m.trim((u-512,y-188,-476),(u+512,y-100,h+233),PLATE,48)
    m.structural((RAIL,y-484,-560),(SOUTH,y-343,438),ARMOUR,64)
    m.trim((RAIL,y-342,-362),(SOUTH,y-305,2464),CLIP,64)
    # A vertical black reveal separates the two leaves. Keep the
    # centreline and the sill in view directly through the road gate.
    m.structural((x-540,y-237,-445),(x+540,y-165,693),ARMOUR,32)
    for side in (-1,1):
        def box(u,a,z,v,b,top,mat):
            left,right = sorted((x+side*u,x+side*v))
            m.trim((left,y+a,z),(right,y+b,top),mat)
        def angle(points,lo,hi,mat):
            m.detail.append(m.prism("xz", [(x+side*u,h) for u,h in points],y+lo,y+hi,mat,24))
        # The pressed faces sit in shadow under the two sloping cheeks.
        angle(((3,8),(267,8),(267,210),(183,302),(3,302)), -165,-149,PLATE)
        angle(((192,318),(283,217),(385,210),(430,318)), -165,-80,ARMOUR)
        angle(((267,8),(370,8),(385,210),(283,217),(267,200)), -165,-42,ARMOUR)
        angle(((381,8),(552,8),(552,494),(445,590),(390,322)), -165,93,PLATE)
        angle(((379,328),(430,505),(305,791),(213,791),(281,328)), -165,-21,ARMOUR)
        angle(((277,371),(220,625),(63,625),(63,371)), -165,-97,PLATE)
        box(5,-149,67,16,-138,294,IRON)
        box(68,-149,126,243,-135,141,ARMOUR)
        box(3,-165,311,188,-85,365,PLATE)
        box(12,-85,327,172,-80,333,STEEL)
    m.finish()


def inspection(m):
    x = GATE
    # Powered housings and complete gate models. Never expose the reverse
    # of the unsupported gun shield used above the Nova Prospekt cliffs.
    def barrier(dx,variant="med02b"):
        m.prop(CP+"combine_barricade_"+variant, (x+dx,Y+20,PIVOT),90)
    m.prop("combine_gate_vehicle",(x,Y,PIVOT),90,kind="dynamic",
           name="es_vehicle",disableshadows=1)
    for sign in (-1,1):
        barrier(sign*192,"tall02b")
    m.prop("combine_gate_citizen",(x+320,Y+4,PIVOT),90,kind="dynamic",
           name="es_control_gate",disableshadows=1)
    m.prop(CP+"combine_booth_med01a",(x+512,Y-4,PIVOT),90)
    for dx in (-320,-448,-576):
        barrier(dx)
    for sign in (-1,1):
        # Return cheeks block a walk around the fold, leaving the whole
        # bank beyond the old kerb available to approach on foot.
        for j in range(4):
            m.prop(CP+"combine_barricade_med02b",
                   (x+sign*705,Y-62-128*j,PIVOT),0 if sign>0 else 180)
    # A single scan head faces the pedestrian opening. The display
    # identifies Precinct 13 using the localised Combine terminal material.
    sx = x+247
    m.trim((sx-15,Y+93,SLAB-5),(sx+15,Y+120,SLAB+8),PLATE)
    m.trim((sx-8,Y+97,SLAB+8),(sx+8,Y+114,SLAB+42),ARMOUR)
    m.trim((sx-14,Y+95,SLAB+42),(sx+14,Y+119,SLAB+73),PLATE)
    m.trim((sx-12,Y+119,SLAB+45),(sx+12,Y+120,SLAB+69),
           sides(IRON,north=fit("props/combine_display01a",256,256)),8)
    m.finish()
    watch(m)


def apron(m):
    # The road kept its old camber until the weigh strip was poured.
    # The surviving concrete is three HU higher than the asphalt.
    x = GATE
    def deck(points,top,material):
        poly = [(x+u,Y+v) for u,v in points]
        m.detail.append(m.prism("xy",poly,SLAB-17,SLAB+top,material,16,CONC))
    deck(((-256,-763),(256,-763),(256,190),(170,245),(-191,245),(-256,213)),3,SLABS)
    deck(((256,-763),(757,-763),(757,172),(567,363),(256,363)),5,SLABS)
    deck(((-757,-763),(-256,-763),(-256,178),(-573,178),(-757,69)),5,SLABS)
    # The old kerb bends away from the pedestrian side, leaving the
    # service corner clear. A split in the kerb admits the luggage.
    for u,v,w,b in ((249,363,427,922),(249,1002,398,1218)):
        deck(((u,v),(w,v),(w,b-49),(w-37,b),(u,b)),5,SLABS)
        m.trim((x+u-9,Y+v,SLAB-3),(x+u,Y+b,SLAB+6),CURB)
    for sign in (-1,1):
        def pier(l,a,z,r,b,top,mat):
            left,right=sorted((x+sign*l,x+sign*r))
            m.trim((left,Y+a,z),(right,Y+b,top),mat)
        # The freestanding observation towers used to cut into the
        # enclosure. Separate their foundations from the return screens.
        pier(787,-495,18,1123,-193,72,BASE)
        pier(797,-482,72,1113,-206,81,CONC)
        m.prop(CP+"combinetower001",(x+sign*955,Y-344,353),90)
        pier(640,-56,SLAB+4,690,53,SLAB+174,ARMOUR)
        pier(642,53,SLAB+26,688,58,SLAB+148,PLATE)
        pier(637,-60,SLAB+174,693,55,SLAB+183,PLATE)
    # The two utility penetrations face centres of the control boxes.
    for dx in (-387,527):
        m.entity("infodecal",(x+dx,Y+93,SLAB+6),texture="decals/decalstain008a")
    m.finish()


def stop_sign(m,x,y,z):
    # A surviving traffic sign at the entry to the funnel. Trim off the
    # four corners of the original square Source material.
    m.prop(CITY+"signpole001",(x,y,z),90,kind="dynamic_override",disableshadows=1)
    pts = [(-7,-17),(7,-17),(17,-7),(17,7),(7,17),(-7,17),(-17,7),(-17,-7)]
    lo = [(x+a,y+1,z+95+b) for a,b in pts]
    hi = [(a,b+1,h) for a,b,h in lo]
    edges = [[lo[i-1],lo[i],hi[i],hi[i-1]] for i in range(8)]
    m.detail.append(m.polyhedron([lo,hi,*edges],
                    [STEEL,fit("props/signstreet004a",128,128)]+[IRON]*8,8))
    m.finish()


def watch(m):
    # One camera on the civilian throat. Let the arm and LED break the
    # skyline against the booth. Its sensors can be approached obliquely.
    x,y = GATE+414,Y+112
    t = m.trim
    t((x-16,y-16,67),(x+16,y+16,92),PLATE)
    t((x-10,y-11,92),(x+10,y+11,240),ARMOUR)
    t((x-18,y-15,240),(x+19,y+16,257),PLATE)
    t((x-115,y-8,249),(x-18,y+8,257),ARMOUR)
    t((x-121,y-12,243),(x-96,y+12,249),PLATE)
    m.girder("xz",(x-4,183),(x-72,253),y-5,y+5,8,PLATE)
    m.entity("npc_combine_camera",(x-105,y+8,236),targetname="es_checkpoint_eye",
             angles="0 103 0",spawnflags=32,checkpoint=1,innerradius=341,outerradius=767)
    # Distinctive blue monitor by the civilian queue. A pale work light
    # covers an identity check. The vehicle bay stays comparatively dark.
    m.prop(CP+"combine_light001a",(x,y,260),108,solid=0)
    m.lamp((x-32,y+67,228),PUBLIC,114,321)
    m.lamp((GATE+240,Y+139,126),(100,184,248),14,78)
    for dx in (-610,610):
        # Keep the slender mast behind the blast plate. No part of its
        # upright runs through the booth window or the loudspeakers.
        px,py = GATE+dx,Y-112
        t((px-7,py-7,66),(px+7,py+7,163),PLATE)
        t((px-3,py-3,163),(px+3,py+3,405),STEEL)
        m.prop("props_wasteland/speakercluster01a",(px,py,414),90,solid=0)
    m.finish()


def queue(m):
    # Left lane was abandoned when a van stalled. Keep a clear lane for
    # returning traffic. The inspection stop has an open pedestrian back.
    x = GATE
    for sign in (-1,1):
        for j in range(4):
            m.prop(CITY+"concrete_barrier001a",(x+sign*223,-12128+114*j,SLAB),0)
    for y in (-11930,-11816,-11702,-11588):
        m.prop(CITY+"concrete_barrier001a",(x,y,SLAB),0)
    for model,a,b,angle,z in (("car001a_hatchback",-113,-11524,-87,28),
                              ("van001a",-111,-11256,-92,34),
                              ("car003a",111,-11907,-89,22.4)):
        m.prop(VEHICLE+model,(x+a,b,SLAB+z),angle)
    # Passengers were asked to leave their luggage before approaching.
    m.prop(CITY+"suitcase001a",(x-156,-11099,SLAB+10.1),12,kind="physics",spawnflags=1)
    m.prop(CITY+"briefcase001a",(x-104,-11083,SLAB+4.4),angles=(0,106,90),
           kind="physics",spawnflags=1)
    m.prop(CITY+"suitcase001a",(x-292,-11310,SLAB+6.1),angles=(0,78,90),
           kind="physics",spawnflags=1)
    m.prop(CITY+"concrete_barrier001a",(x-241,-11677,SLAB),-13)
    # Wheel spray under the van. The farther mark was dragged towards
    # the open door. Both are grounded in the displacement.
    for a,b,mark in ((-128,-11261,7),(-143,-11412,8),(121,-11929,3),(-212,-11680,6)):
        m.entity("infodecal",(x+a,b,SLAB+1),texture=f"decals/decalstain{mark:03d}a")


def exclusion(m,g):
    perimeter(m,g)
    apron(m)
    inspection(m)
    stop_sign(m,GATE-238,-11064,63)
    queue(m)
