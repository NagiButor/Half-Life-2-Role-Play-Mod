"""A former railwayman's garden below the 30 kV line.

Look south past the old beds from the lane. The roof is a potting shed,
one step off the path, with an open porch wide enough to size up the
inside without entering. Keep the front door, rear window and the
gap between the beds as independent sight lines. Coordinates in the
workshop sketch are relative to finished floor, x along the ridge.
"""
from __future__ import annotations

from architecture import CLIP, Surface, fit, out, sides
from civic import INVISIBLE
from foundry import path
from railway import BASE, CONC, IRON, WARM, ZINC
from wayside import plant, split_rail

FLOOR = (8344, -690, -24)
WHITE = "wood/woodwall050a"
BOARD = "wood/woodwall043a"
SOIL = "nature/forest_dirt_02"
ROOF = "wood/woodwall048_roof"
RED = "wood/woodwall045a"
TAR = "metal/metalroof002a"
METAL = "props_c17/"
WOOD = "props_forest/"
TOOLS = "props_junk/"


def point(x, y, z):
    return tuple(a+b for a, b in zip(FLOOR, (x, y, z)))


def hut(m):
    ha, hb, hc = FLOOR

    def detail(lo, hi, mat, lm=12):
        m.trim(point(*lo), point(*hi), mat, lm)

    def end(a, b, coords, mat, edge=None):
        prism = m.prism("yz", [(hb+y, hc+z) for y, z in coords], ha+a, ha+b, mat, 12, edge)
        m.detail.append(prism)

    # A single uninterrupted stack bond on the foot and full-width
    # courses of boarding over all the cut openings, inside and out.
    deck = Surface(BOARD, .22, .22, rotate=True)
    finish = Surface(RED, .255, .25, sy=4*hc+476)
    lining = Surface("wood/woodwall009a", .225, .246)
    grain = Surface(WHITE, .2, .24)
    fillet = Surface(WHITE, .24, .21, rotate=True)
    m.structural(point(-96,-72,-30), point(96,72,0), sides("brick/brickwall037c", top=deck))
    detail((-96,72,-22), (96,139,0), sides(BOARD, top=deck))
    detail((-100,139,-19), (100,143,0), sides(BOARD, top=deck))

    # The timber frame has no bearing on the districts' visibility.
    # Header and sill stop exactly on the reveals, including at corners.
    def wall(axis, side, windows):
        outside = 72 if axis == 0 else 96
        run = 90 if axis == 0 else 72
        def box(l, r, d, h, z, top, mat):
            if not z < top or not l < r:
                return
            a, b = sorted((side*(d+outside), side*(h+outside)))
            detail(((l,a,z), (a,l,z))[axis], ((r,b,top), (b,r,top))[axis], mat)
        inner = (("north", "south") if axis == 0 else ("east", "west"))[int(side > 0)]
        wall_mat = sides(finish, **{inner: lining})
        cursor = -run
        for left, right, bottom, head in windows:
            box(cursor, left, -6, 0, 0, 116, wall_mat)
            box(left, right, -6, 0, 0, bottom, wall_mat)
            box(left, right, -6, 0, head, 116, wall_mat)
            for a, b in ((left-4, left), (right, right+4)):
                box(a, b, 0, 2, max(0, bottom-2), head+3, grain)
                box(a, b, -7, -6, bottom, head+2, BOARD)
            box(left, right, 0, 2, head, head+3, fillet)
            box(left-5, right+5, 0, 3, head+3, head+4.5, ZINC)
            if bottom:
                box(left-6, right+6, -7, 6, bottom-5, bottom-2, fillet)
                box(left, right, -6, 0, bottom, bottom+2, BOARD)
                # A thin sash, with two lights broken out. No reflective
                # flat wall in the opening or spectator-only glass.
                c = (left+right)/2
                box(c-1, c+1, -4, -1, bottom+2, head, grain)
                for u, v in ((left, c-1), (c+1, right)):
                    box(u, v, -4, -1, head-17, head-15, fillet)
            cursor = right
        box(cursor, run, -6, 0, 0, 116, wall_mat)

    wall(0, 1, ((-62,-4,0,96), (19,71,44,94)))
    wall(0, -1, ((-47,9,52,99),))
    wall(1, -1, ((-34,30,40,96),))
    wall(1, 1, ())
    for s in (-1, 1):
        a, b = sorted((90*s, 96*s))
        faces = [[(ha+i,hb+j,hc+k) for j,k in ((-72,116), (72,116), (0,164))]
                 for i in (a,b)]
        sides_ = [[faces[0][j-1],faces[0][j],faces[1][j],faces[1][j-1]] for j in range(3)]
        ends = [lining,finish] if s > 0 else [finish,lining]
        m.detail.append(m.polyhedron([*faces,*sides_], ends+[BOARD]*3, 12))
        r, q = sorted((s*87,s*90))
        detail((r,-66,111), (q,66,116), Surface(BOARD, rotate=True))
        for y in (-72, 72):
            p, q = sorted((y, y*75/72))
            detail((a,p,0), (b,q,116), grain)
        # Grounds the light silhouette of the turned posts without
        # overriding bullet holes, daylight or the player's view.
        detail((s*88-3,128,0), (s*88+3,134,86), CLIP)
    # The porch roof meets the eave. No face is coincident with the
    # gable. Slates are laid down the slope at a constant texel density.
    for side in (-1, 1):
        end(-107, 107, ((0,164), (90*side,104), (90*side,110), (0,170)),
            BOARD, [BOARD, lining, BOARD, Surface(ROOF, .21, .21, align=True)])
    end(-105, 105, ((72,103), (144,91), (144,95), (72,107)),
        BOARD, [BOARD, BOARD, BOARD, Surface(TAR, .25, .25, align=True)])
    m.finish()
    m.prop(path("allotment_eaves"), FLOOR, solid=0)
    # A salvaged door hangs against the inside return. Its full opening
    # is still wider than the human hull.
    detail((-69,10,1), (-65,65,95), sides(BOARD, east=Surface("wood/wooddoor038a",
                    fit=(218,442), sx=3, sy=67, period=(256,512))))
    for z in (8, 78):
        detail((-65,59,z), (-63,66,z+7), IRON)
    detail((-65,16,43), (-62,19,52), ZINC)
    detail((-62,14,48), (-60,22,50), IRON)
    m.finish()


def contents(m):
    def prop(model, u, v, z, yaw=0, **kw):
        m.prop(model, point(u,v,z), yaw, **kw)

    # Flue, stove and chimney cap share a centre line. The work spot is
    # lit by the west light, leaving the front door to the player.
    # On the stock stove the socket is (-4.8, 10.55, 113.6) in local space.
    prop(WOOD+"furnace01", 56.2, -25.45, 0, 180)
    prop(WOOD+"table_shed", -40, -37, 0, 90)
    prop(METAL+"furniturechair001a", 9, -8, 20, -110, kind="physics")
    prop(WOOD+"furniture_shelf01a", 76, 28, 43, 180)
    # Two shelves of seed tins, with the spaces left by the empty jars.
    for key,v,h,yaw in (("metalcan001a",14,39.4,42), ("metalcan002a",22,39.4,5),
                        ("metalcan001a",31,39.4,132), ("coffeemug001a",42,56.3,-41)):
        prop(TOOLS+"garbage_"+key, 74, v, h, yaw, kind="dynamic_override", solid=0)
    prop(TOOLS+"cardboard_box004a", 76, 22, 57.3, 4, kind="dynamic_override", solid=0)
    prop(TOOLS+"metal_paintcan001a", 75, 18, 25, 10, kind="dynamic_override", solid=0)
    prop(TOOLS+"metal_paintcan001b", 75, 36, 25, 88, kind="dynamic_override", solid=0)
    prop(TOOLS+"garbage_newspaper001a", -60, -44, 37, 27, kind="dynamic_override", solid=0)
    prop(METAL+"metalpot001a", -74, -25, 42.5, 60, kind="physics")
    prop(TOOLS+"metalbucket01a", -75, -31, 8, 5, kind="physics")
    prop(WOOD+"lightfixture01_base", 0, 1, 163, 0, solid=0)
    prop(WOOD+"lightfixture01", 0, 1, 163, 0, solid=0)
    # A low-wattage domestic bulb, warm enough to find the stoop at night.
    m.lamp(point(0,1,107), WARM, 68, 198)
    # Empty cask under the real rain leader at the short side of the stoop.
    prop(METAL+"oildrum001", 116, 132, -9, 128, kind="dynamic_override")
    prop(TOOLS+"shovel01a", 79, 87, 31, kind="physics", angles=(3, 46, -14))
    prop(TOOLS+"bicycle01a", 114, 7, 12, kind="dynamic_override", angles=(-9, 90, 0))
    m.node(*point(-33,114,4))
    m.node(*point(-33,42,4))
    m.entity("env_cubemap", point(-22,8,70), cubemapsize=0)


def evidence(m):
    """Make it possible to take the fruit in any order or never take it.

    A marked specimen is on the table among the kitchen supplies. Nothing
    triggers just because a player walks over the plot. Disabled solids
    must not leave invisible collision or a dead Use target on return.
    """
    m.prop("props_outland/pumpkin01", point(-29,-29,42), 179, kind="dynamic_override",
           solid=0, name="gf_sample", disableshadows=1)
    # Paper tally on the front lip. The vertical reveal is kept
    # clear of the table model so the label stays legible at a low angle.
    tag = sides(BOARD, north=fit("city27/rail/garden_seed", 256, 128))
    m.entity("func_brush", point(-29,-12,31), targetname="gf_label", solidity=1,
             disableshadows=1, children=[m.brush(point(-38,-13,27), point(-20,-12,36), tag, 8)])
    for label,lo,hi in (("gf_pickup", (-43,-41,35), (-16,-10,56)),
                        ("gf_stove", (35,-44,18), (40,-6,73))):
        origin = point(*((a+b)/2 for a,b in zip(lo,hi)))
        m.entity("func_button", origin, targetname=label, spawnflags=1025, wait=.6, sounds=0,
                 children=[m.brush(point(*lo), point(*hi), INVISIBLE)])
    m.entity("logic_relay", point(-31,-17,65), targetname="gf_clear", spawnflags=2,
             events=[out("OnTrigger", key, "Kill") for key in
                     ("gf_sample", "gf_label", "gf_pickup")])

    # One inventory seal on each sill.
    # Even on a restored level neither can fence a visitor inside the hut.
    doc = fit("city27/rail/garden_hold", 512, 512)
    m.entity("func_brush", point(42,74,48), targetname="gf_seal", startdisabled=1,
             disableshadows=1, solidity=1,
             children=[m.brush(point(28,78,30), point(56,79,58), sides(BOARD, north=doc), 8)])
    m.entity("func_brush", point(-96,-8,54), targetname="gf_seal", startdisabled=1,
             disableshadows=1, solidity=1, children=[
                 m.brush(point(-103,-22,27), point(-102,6,55), sides(BOARD, west=doc), 8)])
    m.entity("logic_relay", point(12,44,62), targetname="gf_confiscate", spawnflags=2,
             events=[out("OnTrigger", "gf_crop", "Kill"), out("OnTrigger", "gf_seal", "Enable")])


def beds(m, land):
    # The insulated bed uses the wall's old sleepers. Its cover has
    # already been rolled back, leaving the fruit within reach.
    x, y, z = 7997, -777, -33
    m.trim((x-104,y-49,z-12), (x+104,y+49,z+16), sides(BOARD, top=SOIL))
    m.prop(path("seed_frame"), (x,y,z), solid=0)
    for u,v,a in ((-64,-21,115), (24,-24,271), (56,4,34), (-31,26,20)):
        m.prop("props_outland/pumpkin01", (x+u,y+v,z+22), a, kind="dynamic_override",
               solid=0, name="gf_crop")
    # Leaves which have escaped the net and a few volunteers in the
    # shorter bed. A hand cart fits in the gap between the two.
    for u,v,a in ((-91,18,31), (13,6,72), (76,-36,-71), (61,30,38), (-31,-20,18)):
        m.prop("props_foliage/ferns03", (x+u,y+v,z+13), a, solid=0, name="gf_crop",
               kind="dynamic_override", fademindist=1070, fademaxdist=1320)
    m.prop("props_outland/trough_farm01", (8194,-780,z), 5, kind="dynamic_override")
    m.prop(WOOD+"sawhorse", (8498,-752,z), 88, kind="physics")
    m.prop(WOOD+"log", (8513,-816,z+10), 4)
    plant(m, land, "rose", (8441,-828,50), (7863,-767,198), (7971,-854,110),
          (8594,-664,128), (8563,-452,92))
    plant(m, land, "tuft", (7920,-704,91), (7901,-735,120), (8084,-839,9),
          (8023,-707,25), (8121,-797,235), (7985,-699,150), (8235,-628,33),
          (8348,-605,74), (8428,-483,24), (8482,-441,2))
    plant(m, land, "hazel", (8101,-879,5), (7874,-843,55), (8395,-884,44),
          (8521,-899,15), (8536,-526,112), (8577,-526,49))
    split_rail(m, land, (7821,-893), [(0,256), (0,256), (0,256), (83,256), (90,256)])
    # The public path passes the beds diagonally. Keep the old opening
    # oriented towards the approach, not onto the service tracks.
    split_rail(m, land, (8618,-383), [(173,128), (175,128)])
    m.node(8124,-540,-21)
    m.node(8259,-411,-21)
    m.node(8140,-668,-21)
    m.finish()


def allotment(m, land):
    hut(m)
    contents(m)
    evidence(m)
    beds(m, land)
