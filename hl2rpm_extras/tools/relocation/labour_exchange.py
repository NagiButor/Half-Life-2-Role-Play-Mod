"""The commandeered postal labour office on the tram side of the square.

One office occupies the middle bay of the five-bay ministry. Coordinates
also set the screen centre for the campaign terminal. Keep its client and
all of the actionable machinery out of the view behind the station glass.
"""
from architecture import Surface
from foundry import path as casting
from railway import ASHLAR, STEEL, IRON

FRONT = (1050, -1536)
AXIS = FRONT[0]-390
DEPTH = FRONT[1]
ARMOUR = "metal/metalcombine002"
SWITCH = "models/props_combine/combine_intmonitor001.mdl"
MONITOR = "props_combine/combine_monitorbay"


def screen(level):
    # Center of the stock screen, in its local axes, is (-3.9,-1.55,27.8).
    # The metal face of the building is 16 units from the street survey.
    return (AXIS-1.55, DEPTH+27, level+32.2)


def exchange(m, level, offset=0, *, distant=False):
    x, y, z = AXIS, DEPTH+offset, level
    m.prop(casting("register_arm"), (x, y, z), solid=0)
    for dx, key in ((156, "remittance"), (-156, "register_case")):
        m.prop(casting(key), (x+dx, y+4, z), solid=0 if distant else 6)
    # The front of the stock bay faces +X. Its pivot is left of the
    # display, not at the centre of the mechanical housing.
    m.prop(MONITOR, (x+21, y+82, z+276), 90, kind="dynamic_override", solid=0,
           modelscale=1.42, DisableBoneFollowers=1, disableshadows=1)
    if distant:
        return

    # The original plinth, hood and surrounds still belong to the masonry.
    # Behind the reader is a blank steel return. No screen-sized brush,
    # invisible use button or extra layer over the terminal face.
    t = m.trim
    t((x-49, y+4, z+5), (x+49, y+16, z+105), Surface(ARMOUR, .22, .22))
    t((x-53, y+16, z+5), (x+53, y+30, z+25), IRON)
    t((x-54, y+16, z+25), (x+54, y+34, z+29), STEEL)
    t((x-73, y+26, z), (x+73, y+46, z+5), ASHLAR)
    # The workshop guard rails and the old bell for the northbound tram
    # use a separate circuit. This line runs above both trolley conductors.
    for i, (begin, end, droop) in enumerate((
            ((x+96, y+69, z+429), (505, -584, z+261), 3),
            ((x+96, y+69, z+421), (505, -584, z+245), 5))):
        key = f"sq_dispatch_{i}"
        m.entity("move_rope", begin, targetname=f"sq_riser_{i}", NextKey=key, Slack=droop,
                 Subdiv=3, MoveSpeed=64,
                 Type=0, RopeMaterial="cable/cable", Width=2.25, TextureScale=1,
                 PositionInterpolator=2, Collide=0, Breakable=0, Barbed=0)
        m.entity("keyframe_rope", end, targetname=key, Type=0, Width=2.25, RopeMaterial="cable/cable")
    m.lamp((x, y+51, z+76), (115, 170, 228), 44, 157)
    m.finish()
