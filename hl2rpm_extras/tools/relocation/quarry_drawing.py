"""Setting-out dimensions of the disused stone-loading plant on the ore spur.

The earlier railway runs along the Y axis. Looking down the cart track
(+X), the left skyline is the haulage line, the falling ground on the right
is the settling pond. A later Combine connection cuts across both axes.
All dimensions are in Hammer units. The roof, factory piers, loading gauge
and carrier elevations share this drawing with Blender and the VMF.
"""
from math import atan2, degrees, hypot

SHAFT = (13788, -3344)
SHOES = (87, 129)
SOLE = 162
INTAKE = (12060, -2480, 484)
DX, DY, RISE, BAYS = 324, -162, 63, 5
RUN = hypot(DX, DY)
YAW = degrees(atan2(DY, DX))
TRUSS_DEPTH = 64
# Width of the lower bearings. The piers straddle the old inspection road.
SPANS = ((1, 100), (3, 278))
BAY_LEG = 74
# The incoming skew truss takes a bite out of the western walk. Keep the
# outside handrail, support angles and folded toe off the carrier flange.
WEST_GAP = (-12,136)


def station(index, along=0, across=0, z=0):
    x,y,h = INTAKE
    return (x+index*DX+(along*DX-across*DY)/RUN,
            y+index*DY+(along*DY+across*DX)/RUN,
            h+index*RISE+along*RISE/RUN+z)


def inlet_point(x, u, z):
    """Point on a vertical slice through the skew carrier, relative to the head."""
    a, b, h = station(BAYS)
    x0, y0 = a-SHAFT[0], b-SHAFT[1]
    s = ((x-x0)*RUN+DY*u)/DX
    return x, y0+(DY*s+DX*u)/RUN, h-SOLE+s*RISE/RUN+z


def seat(index, height, side):
    x,y,h = station(index, across=side*BAY_LEG)
    return x,y,h-TRUSS_DEPTH-height
