"""East inspection lanes. Pedestrians queue at their own shutter. The foot lane is on +X, the road gate is
on axis, and the civilian return on -X leads back out under the power line.
"""
from architecture import CLIP, fit, sides
from east_fields import GATE, RAIL, SOUTH
from railway import STEEL, IRON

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
        h = round(g.height(u,y))
        variant = 3 if i in (-7,4,10) else 2 if i in (-4,2,8) else 1
        m.prop(CP+f"combineinnerwallcluster1024_00{variant}a",(u,y,h+306+(i%3)*44),90)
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
        m.prop(CP+"combinetower001",(x+side*660,y+346,337),90)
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
        for j in range(5):
            m.prop(CP+"combine_barricade_med02b",
                   (x+sign*689,Y-62-128*j,PIVOT),0 if sign>0 else 180)
    # A single scan head faces the pedestrian opening. The display
    # identifies Precinct 13 using the localised Combine terminal material.
    sx = x+247
    m.trim((sx-15,Y+93,SLAB-5),(sx+15,Y+120,SLAB+8),PLATE)
    m.trim((sx-8,Y+97,SLAB+8),(sx+8,Y+114,SLAB+42),ARMOUR)
    m.trim((sx-14,Y+95,SLAB+42),(sx+14,Y+119,SLAB+73),PLATE)
    m.trim((sx-12,Y+119,SLAB+45),(sx+12,Y+120,SLAB+69),
           sides(IRON,north=fit("props/combine_display01a",256,256)),8)
    m.finish()
    m.prop(CP+"combinecamera001",(x+484,Y+39,SLAB+201),112,
           kind="dynamic_override",solid=0,disableshadows=1)
    for a in (-576,576):
        m.prop("props_wasteland/speakercluster01a",(x+a,Y+32,SLAB+325),90,solid=0)
        m.trim((x+a-4,Y+28,SLAB-7),(x+a+4,Y+36,SLAB+329),STEEL)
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
    inspection(m)
    queue(m)
