"""Door pairs for large rooms that have their own BSP and save snapshot."""
from __future__ import annotations

from functools import lru_cache
import json
from pathlib import Path

from architecture import CARDINAL, Surface, TRIGGER, out, sides
from civic import IRON, STEEL, enamel
from world.meridian_cells import project


@lru_cache
def atlas():
    path = Path(__file__).resolve().parents[1] / "world" / "world_layout.json"
    return project(json.loads(path.read_text(encoding="utf-8-sig")))


def portal(m, cell, door, facing, *, narrow=False, label=None, distance=116, locked=False, entry_yaw=None):
    """Place the moving parts on the playable side of a structural return.

    The face lies exactly at the shared XY anchor. +u is right while facing
    the door. +v is toward the room. Leave 8 HU between face and backing.
    """
    world = atlas()
    edge = world["links"]["d_" + door]
    x, y = edge["anchors"][cell]
    z = edge["floor"][cell]
    dest = edge["b"] if edge["a"] == cell else edge["a"]
    landmark = edge["landmark"]
    angle = CARDINAL.index(facing)
    dx, dy = [(1, 0), (0, 1), (-1, 0), (0, -1)][angle]

    def point(u, v, h):
        return x+dx*v-dy*u, y+dy*v+dx*u, z+h

    def bounds(a, b, d0, d1, h0, h1):
        first, second = point(a, d0, h0), point(b, d1, h1)
        return tuple(map(min, first, second)), tuple(map(max, first, second))

    # Close the structural recess with a frame. The two blue leaves are
    # visually distinct from the single fire door on the staff stair.
    half = 26 if narrow else 49
    h = 103 if narrow else 110
    for side in (-1, 1):
        u = side*(half+4)
        m.trim(*bounds(u-4, u+4, -7, 4, 0, h+8), STEEL)
        m.trim(*bounds(u-2, u+2, 4, 6, 0, 26), IRON)
    m.trim(*bounds(-half, half, -7, 4, h, h+8), STEEL)
    m.trim(*bounds(-half, half, -2, 6, 0, 1.5), IRON)
    if label:
        enamel(m, label, point(0, 2, h+22), facing, 84 if narrow else 117,
               18 if narrow else 27, thickness=11)
    m.finish()
    if narrow:
        mat, u0, v0, w, height = "metal/metaldoor042a", 17, 68, 222, 438
    else:
        mat, u0, v0, w, height = "metal/metaldoor001a", 29, 50, 454, 459
    # The original door material includes a black surround. Crop to the
    # jambs while keeping the absolute texture shift for Hammer.
    ustart = dx*y-dy*x-half
    face = Surface(mat, 2*half/w, (h-1.5)/height,
                   (u0-ustart*w/(2*half)) % (256 if narrow else 512),
                   (v0+(z+h)*height/(h-1.5)) % 512)
    plate = sides(IRON, **{facing: face})
    m.entity("func_button", point(0, -3, h/2),
             targetname=landmark+"_use", spawnflags=1025 | (2048 if locked else 0), wait=.65, sounds=0,
             locked_sound=10,
             children=[m.brush(*bounds(-half, half, -6, 0, 1.5, h), plate, 8)],
             events=[out("OnPressed", landmark+"_travel", "ChangeLevel", delay=.07)])
    m.entity("info_landmark", point(0, 0, 48), targetname=landmark)
    m.entity("info_target", point(0, distance, 5), targetname=landmark+"_entry",
             angles=f"0 {angle*90 if entry_yaw is None else entry_yaw} 0")
    m.entity("trigger_transition", targetname=landmark,
             children=[m.brush(*bounds(-half-42, half+42, 0, 152, 0, 128), TRIGGER)])
    m.entity("trigger_changelevel", targetname=landmark+"_travel",
             spawnflags=2, map=world["cells"][dest]["map"], landmark=landmark,
             children=[m.brush(*bounds(-half, half, 0, 8, 0, h), TRIGGER)])



def platform(m, cell, service, yaw):
    """A vehicle is boarded by agreement with the driver. Never on touch.

    A receiving stop still has a landmark and a safe place to stand, but
    cannot initiate this service in reverse. A return train has its own
    timetable and landmark, independently of any route back on foot.
    """
    edge = atlas()["links"]["d_ride_" + service]
    lm = edge["landmark"]
    x, y = edge["anchors"][cell]
    z = edge["floor"][cell]
    m.entity("info_landmark", (x, y, z+48), targetname=lm)
    m.entity("info_target", (x, y, z+5), targetname=lm+"_entry",
             angles=f"0 {yaw} 0")
    m.entity("trigger_transition", targetname=lm,
             children=[m.brush((x-56, y-88, z), (x+56, y+88, z+114), TRIGGER)])
    if cell == edge["a"]:
        m.entity("trigger_changelevel", targetname=lm+"_travel",
                 map=atlas()["cells"][edge["b"]]["map"], landmark=lm, spawnflags=2,
                 children=[m.brush((x-25, y-23, z), (x+25, y+23, z+87), TRIGGER)])