"""Working pointers for the stock 64-unit station clock.

The unscaled dial has a printed face at local X=-1 and glass at X=2.
Both pointers face local +Y and pivot at the axle.
Source pitch therefore turns the twelve down towards three for negative
angles, as on the older shaft clocks in the dispatch hall and gasworks.
"""
from math import cos, sin, radians

import foundry

DIAL = "props_trainstation/trainstation_clock001"
HOUR = "dial_hour"
MINUTE = "dial_minute"
LAYERS = ((HOUR, "_hour", -.31), (MINUTE, "_minute", .58))


def clock(m, key, at, yaw, scale=1):
    """Fit the two pointers below the glass. Both use the RPG world clock."""
    if scale <= 0:
        raise ValueError("A dial must have a positive scale")
    if scale == 1:
        m.prop(DIAL, at, yaw, solid=0)
    else:
        m.prop(DIAL, at, yaw, kind="dynamic_override", modelscale=scale,
               DisableBoneFollowers=1, disableshadows=1, solid=0)
    x, y, z = at
    dx, dy = cos(radians(yaw)), sin(radians(yaw))
    for part, suffix, distance in LAYERS:
        centre = x+dx*distance*scale, y+dy*distance*scale, z
        m.prop(foundry.path(part), centre, yaw-90, kind="dynamic_override",
               name=key+suffix, modelscale=scale, DisableBoneFollowers=1,
               disableshadows=1, disableshadowdepth=1, solid=0)
    m.entity("rpm_wall_clock", (x+dx*4*scale, y+dy*4*scale, z),
             targetname=key, dial_yaw=yaw-90, hour_hand=key+"_hour",
             minute_hand=key+"_minute")


def _needle(m, minute):
    from station_iron import X, Y, Z, Vector, IRON, EDGE
    q = m.lod
    length = 23.55 if minute else 15.86
    stem = .54 if minute else .87
    shoulder = 1.18 if minute else 1.92
    m.section("blued steel")
    # Keep the tip clear of the Roman numerals. The diamond is wider
    # on the short pointer so both hands still read at a distance.
    if q == 2:
        side = [(stem,-4.66), (stem,length*.61), (shoulder,length*.73),
                (.18,length)]
    else:
        side = [(.54,-5.2), (.72,-3.35), (stem,-1.14), (stem,length*.49),
                (stem*.83,length*.58),(shoulder,length*.72),
                (shoulder*.72,length*.79), (.24,length)]
    outline = [(-x,z) for x,z in side] + list(reversed(side))
    m.skin([[Vector((x,y,z)) for x,z in outline] for y in (-.27,.27)], IRON)
    if q < 2:
        m.turn((0,0,-4.88), [(-.31,1.52),(.31,1.52)] if q else
               [(-.31,1.4), (-.17,1.68), (.18,1.68),(.31,1.4)], IRON,
               (14,8)[q], axes=(Z,X,Y))
        if not minute:
            m.turn((0,0,0), [(-.34,2.14),(.34,2.14)], IRON, (14,8)[q],
                   axes=(Z,X,Y))
    if minute:
        m.section("collet")
        profile = [(-.35,1.81),(.38,1.81),(.56,1.4),(.59,.96),(.83,.78)]
        if q:
            profile = [(-.35,1.7),(.45,1.7),(.68,1.28)] if q == 1 else [(-.33,1.61),(.65,1.6)]
        m.turn((0,0,0), profile, EDGE, (16,10,6)[q], axes=(Z,X,Y))


def dial_hour(m):
    _needle(m, False)


def dial_minute(m):
    _needle(m, True)
