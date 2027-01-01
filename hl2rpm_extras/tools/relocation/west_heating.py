"""Paired tails for the existing cast radiators in the station half-landing.

The radiator owns collision. These short returns end behind its front face
apart from the wheel and are never a separate obstacle on the stair.
The placement datum is the stock model origin with the castings facing -Y.
"""
from math import cos, sin, pi


def heating_return(m):
    from station_iron import X, Y, Z, EDGE, IRON, TIN, circle, arc
    q = m.lod
    n = (10, 7, 5)[q]
    # Socket centres on furnitureRadiator001a, measured in the -90° pose.
    # The dado is two units shallower than the skirting at the lower tail.
    for z, wall, upper in ((13.79, 12, True), (-13.69, 10, False)):
        m.section("flow" if upper else "return")
        path = [(-23.83, -1.27, z)]
        path.extend((-36.8-3.15*sin(a), 1.88-3.15*cos(a), z)
                    for a in arc((5, 3, 1)[q], 0, pi/2))
        path.append((-39.95, wall+.5, z))
        m.sweep(path, circle(.99, n), Z, EDGE)
        if q < 2:
            # Ferrule over the end thread. The hex nut and wall plate
            # have different profiles so the joint reads from a low eye.
            m.turn((-24.48, -1.27, z), ((-2.34, 1.38), (-2.12, 1.69),
                   (-.61, 1.69), (-.42, 1.9), (.29, 1.9)), TIN, 6, axes=(Y, Z, X))
            m.turn((-39.95, wall, z), ((-1.46, 1.3), (-1, 1.44),
                   (-.48, 2.06), (.3, 2.06)), IRON, n, axes=(Z, X, Y))
        if q == 0:
            for a in (-36.45, -27.25):
                m.round((a-.28, -1.27, z), (a+.28, -1.27, z), 1.28, Y, IRON, 10)
    if q == 2:
        return
    m.section("stopcock")
    x, z = -31.59, 13.79
    m.turn((x, -1.27, z), ((-2.54, 1.36), (-1.61, 1.9), (1.61, 1.9), (2.54, 1.36)),
           IRON, n, axes=(Y, Z, X))
    m.round((x, -6.36, z), (x, -2.53, z), .63, X, TIN, 8)
    if not q:
        m.round((x, -4.07, z), (x, -2.49, z), 1.21, Z, IRON, 6)
    # Turn the stem towards the room, leaving space below the sill.
    m.hoop((x, -6.03, z), 2.84, .64, Y, IRON, (16, 9)[q], depth=.76)
    m.round((x, -6.64, z), (x, -5.49, z), .92, Z, TIN, 6)
    for dx, dz in circle(2.78, 3, .28):
        m.round((x, -6.03, z), (x+dx, -6.03, z+dz), .28, Y, IRON, 5)
