"""The paired arches at the tram hotel.

The model origin of the bow is on the masonry chord at the first
floor. Each room front sits tangent to the masonry. Reuse those frames
across the curve. Only the former reading room has an open balcony.
"""
from math import cos, pi, sin

from mathutils import Vector

from bank_cast import bay_light
from station_iron import IRON, STONE, X, Y, Z, ZINC, clip_rect
from studio_cast import frame
from tram_hotel import BASE, CROWN, STEP, SWEEP, point

RENDER="pest_render"
LIME="limewash"
CURB="socle"


def hotel_bow(m):
    """In plan the arcade springs out 40 HU between two flat wings."""
    q=m.lod
    n=(40,30,20)[q]
    arc=[-SWEEP+k*2*SWEEP/n for k in range(n+1)]
    def section(z,d):
        row=[Vector((x,-v,z-BASE)) for x,v in (point(t,d) for t in arc)]
        return [*row,Vector((row[-1].x,1.,z-BASE)),Vector((row[0].x,1.,z-BASE))]
    def ring(profile,mat):
        m.skin([section(z,d) for z,d in profile],mat)
    m.section("arcade")
    # Start the UVs on the same corner even when the LOD changes.
    # Transfer the two courses through the projecting piers below.
    ring(((153,-2.),(156,5.),(161,6.),(164,0)),STONE)
    ring(((164,0),(430,0)),RENDER)
    ring(((430,2),(433,9),(438,9),(442,2)),STONE)
    ring(((442,0),(CROWN,0)),LIME)
    ring(((CROWN,5),(579,15),(583,15),(586,8)),STONE)
    ring(((586,0),(642,0)),RENDER)
    ring(((642,7),(648,14),(653,14),(656,21),(662,21)),STONE)
    ring(((662,22),(665,22),(673,-1)),ZINC)
    m.section("reading room")
    # Rounded balcony and curved coping in front of the three middle
    # leaves. The rail dies in the reveals at either end.
    end=1.51*STEP
    ends=(28,20,12)[q]
    def edge(t,d,h):
        x,v=point(t,d)
        return Vector((x,-v,h-BASE))
    def row(d,h):
        return [edge(-end+2*end*i/ends,d,h) for i in range(ends+1)]
    m.sweep(row(16,165),clip_rect(8,35,.9 if not q else 0),Z,STONE)
    m.sweep(row(32,168),clip_rect(3,6),Z,CURB)
    for z in (174,206):
        m.sweep(row(30,z),clip_rect(3.4 if z==206 else 2.3,3.5),Z,IRON)
    for side in (-end,end):
        for z in (174,206):
            m.beam(edge(side,0,z),edge(side,30,z),3.,3.,Z,IRON)
        for d in (8,18):
            m.box(edge(side,d,190),(1.8,1.8,32),IRON)
    for j in range(31):
        major=j%5==0
        if q==2 and not major and j%2:
            continue
        a=end*(j/15-1)
        radius=3.65 if major else 1.62
        m.box(edge(a,30,189),(radius,radius,39 if major else 32),IRON)
        if major and q<2:
            m.box(edge(a,30,209),(5.2,5.2,4),CURB,.57)
        if not major and not q:
            m.box(edge(a,30,198),(3.2,3.2,3.5),IRON,.28)
    m.section("corbel tables")
    for i in range(6):
        t=(i-2.5)*STEP
        tangent=Vector((cos(t),sin(t),0.))
        # A tapered corbel below each pier transfers the projection
        # back to the ground-floor entablature.
        a=edge(t,8,154)
        foot=Vector((a.x,-13.,118-BASE))
        m.beam(foot,a,14.,10.,tangent,STONE,1.4)
        m.box(foot,(19,11,11),CURB,.8)
        if 0<i<5:
            m.beam(edge(t,3,144),edge(t,30,161),8.,8.,tangent,IRON,.8)
        m.beam(edge(t,2,163),edge(t,2,378),13.,7.,tangent,LIME,.7)
        m.box(edge(t,4,377),(17,12,6),STONE)
        if q<2:
            m.box(edge(t,4,364),(16,9,4),STONE)
            m.box(edge(t,2,280),(16,9,5),STONE)
            m.beam(edge(t,5.7,287),edge(t,5.7,364),5.,3.5,tangent,STONE,.61)
        # Stone blocks rather than a repeat of the same attic window.
        m.box(edge(t,2,611),(13,9,53),LIME)
        m.box(edge(t,6,636),(18,13,6),STONE)
        if not q:
            m.box(edge(t,6.5,611),(6,2,27),STONE,.7)
    if q<2:
        for n0 in range(35):
            top=edge((n0-17)*STEP/7,6,568)
            m.box(top,(7,10,10),STONE,1 if q==0 else 0)


def hotel_lights(m):
    """A shallow stone arch ties two floors together. A pair of
    smaller lights belongs to the service floor above the string."""
    q=m.lod
    def pane(x,w,sill,head,var,rise=0):
        a=(x-w,-.2,0)
        b=(x+w,-.2,0)
        bay_light(m,Vector(a),Vector(b),sill-BASE,head-BASE,var,rise)
    m.section("paired windows")
    pane(0,34,170,267,2)
    pane(0,36,300,398,0,21)
    for s in (-1.,1.):
        pane(21*s,19,464,549,int(s+1),12)
        m.box((s*36.,-1.8,218.-BASE),(5.,7.,104.),LIME)
        m.box((s*37.5,-1.65,338.-BASE),(5.,7.,79.),LIME)
    m.section("mouldings")
    frame(m,0,-4,377-BASE,44,44,7.4,13.,STONE)
    if q<2:
        frame(m,0,-10.,377-BASE,48,47,2.8,4.1,CURB)
        m.box((0,-5,416-BASE),(10.,15.,16.),STONE,1.)
    m.box((0,-5.,270.-BASE),(82.,14.,6.),STONE,.84)
    m.box((0,-3.,454.-BASE),(91.,12.,6.),STONE,.52)
    m.box((0,-3.,285.-BASE),(68.,10.,21.),LIME)
    if not q:
        m.box((0,-8.2,285.-BASE),(54.,1.7,12.),STONE,.42)
    if q<2:
        for s in (-1,1):
            frame(m,s*21,-4.,537-BASE,17.,16.,4.,8.,STONE)
        m.box((0,-2.,502.-BASE),(6.,7.,86.),STONE,.8)
    # The garret vents are slotted back into a solid stone parapet.
    m.box((0,-2.,609.-BASE),(67.,8.,34.),STONE,.9)
    m.box((0,-6.6,609.-BASE),(57.,1.5,24.),IRON)
    if q<2:
        for z in (601,609,617):
            m.beam((-28.,-8.,z-BASE),(28.,-8.,z-BASE),3.,2.,Y,ZINC)


def hotel_service(m):
    """Service rooms over the boiler yard. The sash is hung behind a
    stone hood. Keep the drip and both jambs even across the street."""
    q=m.lod
    m.section("service lintel")
    bay_light(m,Vector((-36,-.18,0)),Vector((36,-.18,0)),25,109,1)
    for s in (-1,1):
        x=35.6*s
        m.box((x,-2.,68.),(6.,7.,90.),LIME,.52)
        m.box((x,-4.,108.),(9.,10.,5.),STONE,.65)
        if q<2:
            m.box((x,-5.8,61.),(2.8,2.1,66.),STONE)
            m.box((x,-6.,20.),(7.,11.,9.),CURB,.86)
    m.box((0.,-4.,113.),(83.,12.,6.),STONE,.85)
    m.box((0.,-3.,22.),(82.,13.,4.),STONE,.5)
    if q<2:
        m.box((0.,-4.,117.),(87.,14.,3.),CURB,.5)
        m.box((0.,-6.,20.),(85.,14.,2.),CURB)


def hotel_shutters(m):
    """An unoccupied room. One hinge still holds the nearer leaf out
    beyond the jamb. Folded leaves cover their own sash, never a wall."""
    m.section("storm leaves")
    for s in (-1.,1.):
        swing=.075 if s>0 else .38
        edge=Vector((s*30.,-7.5,0))
        along=Vector((-s*cos(swing),-sin(swing),0))
        front=Vector((s*sin(swing),-cos(swing),0))
        def p(u,d,z):
            return edge+along*u+front*d+z*Z
        for u in (1.5,28.):
            m.beam(p(u,0,25.),p(u,0,109.),3.,3.,along,"joinery")
        for z in (27.,65.,107.):
            m.beam(p(2,0,z),p(27,0,z),2.81,4.,front,"joinery")
        for low,high in ((29.,63.),(67.,105.)):
            n=(9,5,1)[m.lod]
            step=(high-low)/n
            for i in range(n):
                z=low+(i+.5)*step
                ref=front if m.lod==2 else (front-Z*.29).normalized()
                m.beam(p(3.,0,z),p(26.5,0,z),1.5,step*.96,ref,"joinery")
        for z in (30.,100.):
            m.beam(p(0.,1.5,z),p(10.,1.5,z),1.5,2.,front,IRON)
            if m.lod<2:
                m.round(p(0.,0,z-2),p(0.,0,z+2),1.15,X,IRON)


def hotel_vane(m):
    """The decommissioned steel sign cradle. The sign faces are the
    original hotel artwork from mounted materials. Keep the cast frame
    clear of both painted sheets."""
    q=m.lod
    m.section("paired wall fasteners")
    for z in (13.,143.,273.):
        m.box((0,-7,z),(15.,17.,20.),CURB,1.)
        m.beam((0,-12.,z),(0,-55.,z),6.,6.,X,IRON,.61)
        m.beam((0,-15.,z-7.),(0,-41.,z),3.,3.,X,IRON,.4)
        if q<2:
            for x in (-4.,4.):
                for h in (-6.,6.):
                    m.round((x,-14,z+h),(x,-17,z+h),1.65,X,IRON,n=8)
    # The blind end of the box was folded round the old lamp feeds.
    m.section("returned edges")
    for v in (51.,130.):
        m.box((0,-v,143.),(15.,4.,294.),IRON,1.)
    for z in (-2.,288.):
        m.box((0,-90.,z),(15.,83.,4.),IRON,1.)
    if q<2:
        for z in (21.,130.,261.):
            m.box((0,-132.,z),(16.,3.,5.),ZINC,.44)
        for s in (-1.,1.):
            m.beam((0,-39.,273.),(s*31.,-6.,311.),3.,2.6,Z,IRON)
            m.box((s*31.,-5.,311.),(6.,12.,10.),IRON)
    if not q:
        m.sweep([(0,-55.,287.),(0,-55.,295.),(0,-53.,297.),(0,-19.,297.),
                 (0,-15.,293.),(0,-15.,273.)],clip_rect(2.,2.),X,IRON)
