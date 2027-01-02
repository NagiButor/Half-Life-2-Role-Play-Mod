"""The public ration signal outside West Station.

A salvaged street monitor faces the arrival steps. Ration hours are
set by the same clock as the queue. The public response follows the
arm and the card reader, so nobody is promised a meal by the screen.
"""
from math import cos, sin, radians

FRAME = "combine_room/combine_monitor002"
CENTRE = (-148, 520, 189)
TILT, YAW = 14, 70
SIGNAL = "sq_issue_signal"
SHIFT = "sq_issue_shift"
RESET = "sq_issue_reset"
RETURN = "sq_issue_denied"
PANELS = ("public", "priority", "packet", "reject")
POLL = "sq_issue_refresh"
COLOUR = ((.063,.22,.31), (.26,.2,.07), (.11,.32,.32), (.52,.14,.045))


def skin(code):
    return str(PANELS.index(code))


def project(point):
    """Backplate mounting holes in the upright bracket's coordinates."""
    x, y, z = point
    a, b = radians(TILT), radians(YAW)
    flat = x*cos(a)+z*sin(a)
    return (flat*cos(b)-y*sin(b), flat*sin(b)+y*cos(b), z*cos(a)-x*sin(a))


def shift_outputs():
    from architecture import out
    return [out("OnFalse", SIGNAL, "Skin", skin("public")),
            out("OnTrue", SIGNAL, "Skin", skin("priority"))]


def pulse(code):
    """Cancel the previous timer before arming a fresh pulse.

    Read the current shift on expiry. An arm already moving at 17:59
    may still be finishing when the public window closes.
    """
    from architecture import out
    return [out("OnTrigger", POLL, "Disable"),
            out("OnTrigger", RESET, "CancelPending"),
            out("OnTrigger", SIGNAL, "Skin", skin(code)),
            out("OnTrigger", RESET, "Trigger", delay=.04)]


def install(m, offset=0, *, distant=False):
    from architecture import MOMENTARY, out
    from foundry import path
    x, y, z = CENTRE
    at = x, y+offset, z
    angles = (TILT, YAW, 0)
    m.prop(FRAME, at, angles=angles, solid=0 if distant else 6)
    m.prop(path("issue_cradle"), at, solid=0)
    m.prop(path("issue_screen"), at, angles=angles, kind="dynamic_override",
           solid=0, name=SIGNAL, skin=0, DisableBoneFollowers=1,
           disableshadows=1, disableshadowdepth=1, ResponseContext=MOMENTARY)
    m.entity("logic_branch", (x, y+offset, z+8), targetname=SHIFT,
             InitialValue=0, ResponseContext=MOMENTARY, events=shift_outputs())
    # A shift edge can occur in the middle of a transaction. Record
    # it immediately, but postpone the public readout until the arm rests.
    m.entity("logic_relay", (x-10,y+offset,z+8), targetname=POLL, spawnflags=2,
             ResponseContext=MOMENTARY,
             events=[out("OnTrigger", SHIFT, "Test")])
    if distant:
        return
    m.entity("logic_relay", (x+10,y,z), targetname=RESET, spawnflags=2,
             ResponseContext=MOMENTARY,
             events=[out("OnTrigger", POLL, "Enable", delay=2.12),
                     out("OnTrigger", SHIFT, "Test", delay=2.12)])
    m.entity("logic_relay", (x-10,y,z), targetname=RETURN, spawnflags=2,
             ResponseContext=MOMENTARY,
             events=pulse("reject")+[out("OnTrigger","sq_issue_return","PlaySound")])


def face_x(y):
    """The glass crown clears the control box under the upper clamp."""
    return 53.1 - .00284*y*y


def issue_screen(m):
    from station_iron import Vector, IRON, EDGE, Y, Z
    count = (22,12,6)[m.lod]
    m.section("curved raster")
    # X points at the reader. The back of the lens is opaque and the
    # display is one UV field across all facets and distances.
    rings = []
    for i in range(count+1):
        y = 90.*(i/count-.5)
        x = face_x(y)
        rings.append([Vector((x+d,y,h)) for d,h in
                      ((0.,-92.),(-3.,-92.),(-3.,92.),(0.,92.))])
    m.skin(rings,IRON)
    for i in range(count):
        a, b = .006+.988*i/count, .006+.988*(i+1)/count
        m.charts[i*4+3] = ("signal_public",[(a,.008),(a,.992),(b,.992),(b,.008)])
    m.section("clamping channels")
    for h in (-92.65,92.65):
        m.sweep([(face_x(v)-1.55,v,h) for v in
                 (92.*(i/count-.5) for i in range(count+1))],
                [(-2.35,-1.08),(2.35,-1.08),(2.35,1.08),(-2.35,1.08)], Z, EDGE)
    if m.lod < 2:
        for y in (-45.45,45.45):
            m.beam((face_x(y)-1.5,y,-92.),(face_x(y)-1.5,y,92.),1.25,3.75,Y,IRON,.35)
    if not m.lod:
        for h in (-92.65,92.65):
            for y in (-32., -12., 12., 32.):
                m.round((face_x(y)-.7,y,h),(face_x(y)+.6,y,h),1.34,Y,IRON,8)


def issue_cradle(m):
    """A fork at each of the two mounting pads on the back of the casting."""
    from station_iron import X, Y, Z, IRON, EDGE, TIN, circle, curve
    q = m.lod
    y, h = 436-CENTRE[1], 209-CENTRE[2]
    # The street monitor is asymmetric. Both pads sit on the same side
    # of the lens. The thin rods on the opposite side are cable ends.
    m.section("backplate")
    for z in (-51., 42.):
        m.beam(project((-53.5,29.,z)),project((-60.5,29.,z)),
               14.,22.,Z,"armour",1.)
    m.beam(project((-63.,29.,-54.)),project((-63.,29.,44.)),
           6.6,12.,Y,IRON,.8)
    m.section("bearing forks")
    for side in (-1,1):
        x = -48.+side*24.
        m.box((x,y+1.95,h+2.),(17.,4.,23.),"armour",.8)
        # Seat against the bottom of the projecting kerb, not in the road.
        m.box((x,y-6.,h-11.65),(17.,19.6,3.4),IRON,.58)
        m.box((x,y+1.75,h-8.3),(17.,3.6,5.),IRON,.45)
        for z in (-51.,42.):
            end = project((-62.,29.+side*3.,z))
            m.beam((x,y+3.,h+(-5. if z<0 else 6.)),end,
                   6.3,6.5,X,"armour" if z>0 else IRON,.7)
        if q < 2:
            for a in (-5.5,5.5):
                for dz in (-4.,9.):
                    m.round((x+a,y+3.,h+dz),(x+a,y+5.25,h+dz),1.46,X,EDGE,6)
    m.section("sealed service box")
    m.box((15.,y+5.,h),(37.,10.,21.),"armour",1.3)
    m.box((15.,y+10.5,h),(34.,2.,18.),IRON,.6)
    # A conduit turns back into the service duct behind the edge beam.
    m.round((31.,y+6.,h),(44.,y+6.,h),2.8,Z,IRON)
    m.round((43.,y+6.,h),(43.,y-1.,h),3.1,Z,IRON)
    if q < 2:
        for x in (1.,29.):
            for dz in (-6.,6.):
                m.round((x,y+11.,h+dz),(x,y+12.4,h+dz),.96,X,TIN,6)
    for pin,(a,b,c) in enumerate(((-54.,-16.,0.),(-55.,-32.,-10.),(-57.6,-33.,24.))):
        x = pin*10.+4.
        plug = project((a,b,c))
        # Continue along the axis of the old wire for the last few units.
        lead = curve([(x,y+11.,h),(x,y+24.,h+(pin-1)*16.),
                      project((a-10.,b,c)),plug],(14,9,5)[q])
        m.sweep(lead,circle(1.06,(7,6,4)[q]),X,IRON)
        if q<2:
            m.round((x,y+10.5,h),(x,y+14.,h),2.1,X,TIN)
            m.round(project((a-2.6,b,c)),project((a+2.2,b,c)),1.68,Z,IRON,6)
