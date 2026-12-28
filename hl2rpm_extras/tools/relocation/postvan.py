"""Rolling stock shared by the two stops on the Canal Nine round."""
from architecture import fit, out, sides
from railway import IRON


def mail_van(m, prefix, x, y, floor, *, parked):
    """Hide all moving pieces together, including the shadow and collision.

    The stock shell is a wreck on exposed hubs. The two axles are not
    symmetrical. Place wheels on their actual centres with the tyres on
    the roadway. The rear hatch faces the loading dock at both stops.
    """
    name = prefix + "_mail_van"
    parts = dict(kind="dynamic_override", name=name+"_chassis", StartDisabled=int(not parked))
    m.prop("props_vehicles/van001a_nodoor", (x, y, floor+42), 270, **parts)
    for dx, dy in ((41, -46), (-46, -49), (37, 79), (-40, 77)):
        m.prop("props_vehicles/carparts_wheel01a", (x+dx, y+dy, floor+16.5),
               90 if dx < 0 else 270, solid=0, kind="dynamic_override",
               name=name+"_wheel", StartDisabled=int(not parked))
    boards = []
    for side, face in ((-1, "west"), (1, "east")):
        # Mount to the fixed quarter panel, clear of the sliding door.
        outer = 47.5 if side == 1 else 53.5
        lo, hi = sorted((side*outer, side*(outer-7)))
        finish = sides(IRON, **{face: fit("city27/rail/mailband", 512, 128)})
        boards.append(m.brush((x+lo, y+45, floor+36), (x+hi, y+102, floor+50), finish, 4))
    m.entity("func_brush", targetname=name+"_sign", solidity=1, StartDisabled=int(not parked), children=boards)
    # Replacement laminated screen in the empty windshield frame. Use
    # the measured trapezoid, slanted back between the two A-pillars.
    pane = [(x-42, y-75, floor+54), (x+32, y-75, floor+54),
            (x+26, y-50, floor+84), (x-38, y-50, floor+84)]
    inner = [(u, v+1.4, h) for u, v, h in pane]
    faces = [pane, inner] + [[pane[i-1], pane[i], inner[i], inner[i-1]] for i in range(4)]
    screen = m.polyhedron(faces, ["glass/glasswindow007a"]*2 + [IRON]*4, 8)
    m.entity("func_brush", targetname=name+"_glass", solidity=1,
             StartDisabled=int(not parked), children=[screen])
    if not parked:
        # StartDisabled on prop_dynamic only sets EF_NODRAW. A hidden
        # vehicle must not block the middle road on a pedestrian visit.
        m.entity("logic_auto", (x, y, floor+117), spawnflags=1,
                 events=[out("OnMapSpawn", name+"_chassis", "DisableCollision")])
