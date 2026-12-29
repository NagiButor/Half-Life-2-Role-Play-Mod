"""Reusable fittings for the two ends of the shift train.

The relief van immediately follows the diesel. Its door faces east at
both stops. The coach origin lies five units north of the latch centre.
The gangplate spans the running clearance and overlaps the raised kerb.
"""
from architecture import Surface
from civic import enamel
from doorways import atlas, platform
from railway import STEEL, IRON, NEUTRAL, POST


def relief_train(m, cell):
    if cell not in ("station", "industrial"):
        raise ValueError(cell)
    outbound = cell == "station"
    route = "works" if outbound else "west"
    x, y = atlas()["links"]["d_ride_"+route]["anchors"][cell]
    x -= 140
    for dy, model in ((-542, "diesel"), (5, "boxcar"), (457, "boxcar2"), (909, "tanker")):
        m.prop(POST+model, (x, y+dy, -63), 90, disableshadows=0)
    m.entity("ambient_generic", (x-7, y-732, 63), health=4, radius=605,
             message="ambient/machines/train_idle.wav", spawnflags=0)
    platform(m, cell, "works", 0)
    platform(m, cell, "west", 270)
    t = m.trim
    brass = Surface("city27/rail/ochre", .09, .09)
    # The heel of the folded gangplate sits above both the running board
    # and the coping. The outer lip and the grab handles carry the line colour.
    t((x+50, y-40, 2), (x+103, y+40, 5), brass, 8)
    t((x+57, y-35, 5), (x+95, y+35, 6), "metal/metalfloor007a", 8)
    for side in (-1, 1):
        s = y+36*side
        t((x+48, s-3, -2), (x+73, s+3, 2), IRON)
        t((x+57, s-1, 5), (x+59, s+1, 56), brass, 8)
        for z in (10, 54):
            t((x+47, s-1, z), (x+58, s+1, z+2), STEEL)
        # Hooks for the reversible destination plate catch on the horizontal rib.
        t((x+48, s-1, 58), (x+55, s+1, 61), IRON)
    t((x+52, y-36, 58), (x+55, y+36, 61), IRON)
    enamel(m, "to_works" if outbound else "to_west", (x+57, y, 51),
           "east", 62, 15, thickness=3)
    t((x+52, y-28, 42), (x+55, y+28, 45), STEEL)
    m.finish()
    # One fixed use target. Leaning over the step or crossing the landmark
    # never boards the vehicle. The second press is checked in the RPG layer.
    m.entity("func_button", (x+64, y, 39), targetname="gw_step",
             spawnflags=1025, wait=.35, sounds=0,
             children=[m.brush((x+52, y-34, 5), (x+77, y+34, 77), "tools/toolsinvisible")])
    # A lamp under the notice board lights the roll, not the entire platform.
    board_y = y-158
    t((x+101, board_y-2, 2), (x+105, board_y+2, 123), IRON)
    t((x+97, board_y-6, 0), (x+109, board_y+6, 7), STEEL)
    t((x+98, board_y-3, 119), (x+122, board_y+3, 123), STEEL)
    enamel(m, "timetable_out" if outbound else "timetable_back",
           (x+107, board_y, 76), "east", 44, 64, thickness=3)
    m.prop("props_c17/light_cagelight01_on", (x+115, board_y, 115), 0, solid=0)
    m.lamp((x+139, board_y, 99), NEUTRAL, 88, 243)
    m.finish()
