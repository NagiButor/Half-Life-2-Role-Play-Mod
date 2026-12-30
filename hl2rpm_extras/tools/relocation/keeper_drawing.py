"""Setting out the two intersecting roofs above the old line keeper's post.

Coordinates are relative to the yard benchmark. A station s runs along
the ridge. The horizontal run r is measured outwards to the eave. Both
roofs pitch 3 in 4. The narrower service wing meets the house 16 units
down the west pitch. This drawing controls the actual BSP cut, the
rafters, the valley flashings, and the collision at the missing tiles.
"""
from __future__ import annotations

from typing import NamedTuple


class Pitch(NamedTuple):
    wing: bool
    side: int

    @property
    def peak(self):
        return 234 if self.wing else 246

    def point(self, s, r, dz=0):
        z = self.peak-.75*r+dz
        if self.wing:
            return s, -20+self.side*r, z
        return 112+self.side*r, s, z


# A stock props_c17 door has a 48 by 108 leaf with a hinge halfway up
# its edge. Leave half a unit above the threshold and another under the
# head stop. The plaster opening includes the timber above the door.
HEAD = 114
HALF_LEAF = 24
HINGE = 54.5

FRONT = Pitch(True,1)
REAR = Pitch(True,-1)
WEST = Pitch(False,-1)
EAST = Pitch(False,1)
HOLE = (-192,-96,24,88)


def roof():
    """Convex lath sheets in plan. Below each is a four-unit sarking."""
    def panel(lo,hi,a,b):
        return ((lo,a),(hi,a),(hi,b),(lo,b))

    yield EAST,panel(-188,188,0,132)
    yield WEST,panel(-188,188,0,16)
    yield WEST,((-188,16),(-20,16),(-136,132),(-188,132))
    yield WEST,((-20,16),(188,16),(188,132),(96,132))
    yield REAR,((-244,0),(96,0),(-20,116),(-244,116))
    lo,hi,a,b = HOLE
    yield FRONT,panel(-244,lo,0,116)
    yield FRONT,panel(lo,hi,0,a)
    yield FRONT,panel(lo,hi,b,116)
    yield FRONT,((hi,0),(96,0),(-20,116),(hi,116))


def rafters():
    for s in (-179,-151,-119,-87,-55,-23,9,41,73,105,137,169,182):
        yield EAST,s,132
        yield WEST,s,min(16+abs(s+20),132)
    for s in (-236,-208,-180,-152,-124,-96,-68,-40,-12,16,44,72):
        for pitch in (FRONT,REAR):
            yield pitch,s,min(116,96-s)
