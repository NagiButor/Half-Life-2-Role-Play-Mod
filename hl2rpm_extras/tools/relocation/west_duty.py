"""The old platform supervisor's counter above the exit control.

The station staff use this board to reconcile the last number of each
book of transfers with the first one from the following carriage.
"""
from math import cos, sin
from architecture import fit, sides
from railway import TIMBER
from foundry import path as casting


def duty_board(m):
    """Curved hardwood rail, sprung clip and numbered token pegs.

    The local origin is the middle of the rear mounting face. The changeable
    sheet is a separate use target in the VMF, held by the clip at the top.
    """
    from station_iron import X, Y, Z, WOOD, IRON, TIN, EDGE, circle
    q = m.lod
    m.section("rebate")
    m.box((.91, 0, 0), (2.1, 73, 39.5), WOOD, .37)
    for z in (-20.85, 20.85):
        m.beam((1.57, -39, z), (1.57, 39, z), 3.25, 2.25, X, WOOD, .43)
    for y in (-37.71, 37.71):
        m.beam((1.29, y, -19.78), (1.29, y, 19.78), 2.7, 2.51, X, WOOD, .42)
    # The front is relieved. Neither the lip nor its ledge intersects the card.
    m.box((4.62, 0, -18.65), (5.7, 68, 1.14), WOOD, .26)
    m.box((7.92, 0, -18.26), (1.06, 68, 1.95), WOOD, .19)
    m.section("spring")
    m.box((2.6, 0, 17.96), (1.49, 9, 2.34), IRON, .27)
    if q == 2:
        return
    m.round((3.54, -5.05, 17.2), (3.54, 5.05, 17.2), .58, X, TIN, 9)
    m.beam((3.79, 0, 17.26), (3.11, 0, 14.35), .41, 7.35, X, IRON)
    m.round((3.28, -3.87, 14.28), (3.28, 3.87, 14.28), .32, X, TIN, 8)
    m.section("keys")
    for z in (-2, 13):
        for y in (-30, -21, 21, 30):
            m.round((1.78, y, z), (5.16, y, z+.36), .48, Z, IRON, 7)
            m.round((4.96, y, z+.32), (5.69, y, z+.44), .72, Z, TIN, 8)
    # Only two claim keys were returned. One has slipped off the paper tag.
    for y, z, lean in ((-30, 13, -.14), (21, -2, .27)):
        m.hoop((4, y, z-1.22), 1.73, .39, X, IRON, (14, 8)[q], depth=.38)
        cy, cz = y+sin(lean)*6.91, z-2.78-cos(lean)*6.91
        m.round((3.92, y, z-2.78), (3.92, cy, cz), .38, X, TIN, 7)
        m.beam((3.92, cy, cz), (3.92, cy+1.66*cos(lean), cz+1.66*sin(lean)),
               .53, 1.44, X, TIN)
    if q == 0:
        for y in (-34, 34):
            for z in (-16, 16):
                m.turn((0, y, z), [(1.76, .61), (2.14, .61), (2.27, .41)],
                       IRON, 8, axes=(Y, Z, X))
        m.round((5.21, -7.19, -17.71), (5.82, 1.7, -17.71), .41, X, EDGE, 6)


def office(m):
    from hall import fixed
    # Keep the open door to the stair and the steam returns clear. The west
    # pier is brick at -960, the stone skirting proud of it by six units.
    fixed(m, "props_wasteland/controlroom_desk001b", (-931, -380, 218.63))
    m.prop("props_c17/chair_office01a", (-889, -421, 202.4), 62, kind="physics", spawnflags=1)
    fixed(m, "props_wasteland/controlroom_filecabinet002a", (-935, -465, 236.8))
    # Desktop +235.39. Fixed props have no impact on the use trace above.
    fixed(m, "props_lab/desklamp01", (-940, -337, 244.42), -55, solid=0)
    for i, name in enumerate(("bindergraylabel01b", "binderblue", "binderredlabel")):
        fixed(m, "props_lab/"+name, (-944, -422+i*3.23, 235.36), solid=0)
    fixed(m, "props_lab/clipboard", (-923, -378, 235.41), 74, solid=0)
    fixed(m, "props_c17/paper01", (-937, -393, 237.04), 16, solid=0)
    fixed(m, "props_junk/garbage_coffeemug001a", (-922, -346, 238.28), 84, solid=0)
    m.lamp((-935, -345, 248), (255, 204, 141), 7, 83)
    m.prop(casting("duty_board"), (-960, -380, 270), solid=0)
    # Only the hanging sheet can be read. The board, lamp and room do not
    # borrow its prompt. The pins cover the empty margins of the printed form.
    face = sides(TIMBER, east=fit("city27/rail/entry_tally"))
    m.entity("func_button", (-957.5, -380, 270), targetname="ws_tally",
             responsecontext="rpm_document:Conductor's return", spawnflags=1025, sounds=0,
             wait=.65, children=[m.brush((-958, -396, 254), (-957, -364, 286), face, 4)])
