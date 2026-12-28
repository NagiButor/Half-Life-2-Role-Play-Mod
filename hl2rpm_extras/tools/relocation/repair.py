"""Tram line repair shop and handcart three on the west side of the island."""
from architecture import Surface, fit, sides
from civic import enamel
from facades import Elevation, PITCH, SEAM
from railway import (ASHLAR, BASE, BRICK, GRANITE, IRON, LIME, NAVY, PUBLIC,
                     STEEL, TIMBER, WARM, ZINC)

RED = "metal/metalwall013a"
RUST = "brick/brickwall014a"
SHED = "metal/metalwall032b"
CITY = "props_c17/"
TOOLS = "props_junk/"


def repair(m, z, gutter):
    # Street elevations are centred on the shutter. The wide apron before
    # it is kept clear all the way to the tram lines.
    x, y = -1494, -295
    a = Elevation(m, (x, y, z), "south")
    b = a.band
    # The shop carries on past the kerb. Return its plinth to the tarmac.
    b(434, 490, -332, 0, gutter-z, 0, BASE, world=True)
    a.plinth(490, 332, 191, RUST)
    b(-208, 0, -332, 0, 0, 191, RUST, world=True)
    b(-209, 494, -325, 10, 187, 196, ZINC)
    b(-208, 490, -328, 0, 196, 268, SHED, world=True)
    for u in range(-204, 478, 114):
        b(u, u+109, 0, 3, 197, 267, a.front(fit("metal/metalwall032g")))
    a.pitch(-215, 503, -335, 20, 268, 64, 104, PITCH, end=8)
    b(-215, 501, -334, 23, 266, 273, IRON)
    # Steel shutter set inside a brick reveal. A high red transom faces
    # the end of the pedestrian island, next to the smaller repair window.
    b(-134, 134, 1, 6, 0, 144, a.front(fit(RED, repeats=2)))
    for h in range(13, 141, 16):
        b(-133, 133, 6, 8, h, h+2, RED)
    for u in (-140, 140):
        b(u-8, u+8, 0, 14, 0, 153, STEEL)
        b(u-11, u+11, 0, 18, 0, 33, BASE)
    b(-143, 143, 3, 12, 0, 9, IRON)
    b(-155, 155, -2, 21, 140, 163, IRON)
    a.sign("workshop", 0, 27, 152, 117, 23, 6)
    for u in (242, 373):
        b(u-65, u+65, 0, 4, 0, 150, a.front(fit("brick/brickwall034b")))
        b(u-52, u+52, 0, 10, 20, 26, ASHLAR)
    b(149, 490, 1, 15, 152, 174, RED)
    # Turn the cornice and the blocked-up workshop bay round the corner.
    # The downpipe separates the shop front from the electrical shop.
    lane = Elevation(m, (x+490, y, z), "east")
    lane.band(-13, 332, 0, 12, 152, 174, RED)
    lane.band(-15, 334, -1, 14, 174, 178, IRON)
    lane.band(0, 332, 0, 6, gutter-z, 23, BASE)
    lane.band(189, 319, 1, 5, 0, 151, lane.front(fit("brick/brickwall034b")))
    lane.band(202, 306, 4, 10, 20, 26, ASHLAR)
    lane.band(0, 179, 1, 4, 33, 142, RUST)
    lane.band(22, 150, 4, 9, 74, 117, STEEL)
    lane.sign("workshop_turn", 86, 12, 96, 119, 34, 4)
    for u in (6, 169, 325):
        lane.band(u-6, u+6, 0, 9, 0, 152, RUST)
        lane.band(u-9, u+9, 0, 12, gutter-z, 32, BASE)
    for u in (-188, 455):
        a.pipes(u, 262)
    m.finish()
    # The repair bench projects beyond the track door so a messenger
    # can see it from the kerb even when the work lights are off.
    t = m.trim
    for u in (-174, 154):
        for w in (45, 229):
            b(u-5, u+5, w-5, w+5, 0, 132, STEEL)
            b(u-10, u+10, w-10, w+10, 0, 24, BASE)
            b(u-8, u+8, w-8, w+8, 24, 28, IRON)
        m.girder("yz", (y-228, z+84), (y-164, z+127), x+u-3, x+u+3, 6, IRON)
        m.girder("yz", (y-24, z+137), (y-255, z+123), x+u-4, x+u+4, 8, STEEL)
    b(-188, 169, 221, 237, 118, 133, IRON)
    m.girder("yz", (y-27, z+144), (y-263, z+129), x-196, x+176, 8, SEAM)
    b(-195, 176, 255, 265, 122, 136, RED)
    b(-197, 181, 255, 267, 135, 139, IRON)
    b(-28, 29, 157, 179, 125, 134, IRON)
    m.prop(CITY+"light_industrialbell01_on", (x, y-168, z+125), solid=0)
    m.lamp((x-8, y-172, z+79), WARM, 107, 247)
    # The board is a world item in the RPG layer and can only be taken
    # once. Its lower face is one unit above the planks.
    b(-48, 63, 146, 196, 32, 39, TIMBER)
    b(-45, 60, 149, 194, 6, 10, ZINC)
    for u in (-43, 57):
        for v in (151, 190):
            b(u-3, u+3, v-3, v+3, 0, 33, IRON)
    b(-46, 62, 149, 153, 39, 43, STEEL)
    m.prop(CITY+"tools_wrench01a", (x-27, y-172, z+39.5), 33,
           kind="physics", name="sq_spanner", spawnflags=256)
    m.prop(CITY+"grinderclamp01a", (x+57, y-165, z+40), 0, kind="dynamic_override")
    # A block under the axle and the detached spare tell why it was left.
    m.prop(TOOLS+"pushcart01a", (x-103, y-172, z+34), 270, kind="dynamic_override")
    b(-123, -82, 187, 206, 0, 8, TIMBER)
    b(-117, -89, 190, 203, 8, 11, TIMBER)
    rim = [(7, 3), (3, 7), (-3, 7), (-7, 3), (-7, -3), (-3, -7), (3, -7), (7, -3)]
    for scale, lo, hi, mat in ((1, 39, 43, IRON), (.7, 43, 44, ZINC), (.3, 44, 47, STEEL)):
        m.detail.append(m.prism("xy", [(x+24+i*scale, y-172+j*scale) for i, j in rim],
                                z+lo, z+hi, mat))
    enamel(m, "platform3", (x-103, y-208, z+36), "south", 16, 16, thickness=5)
    m.prop(TOOLS+"wood_pallet001a", (x-93, y-72, z+5), -13, kind="dynamic_override")
    for u in (257, 381):
        m.prop(TOOLS+"bicycle01a", (x+u, y-30, z+23), angles=(0, 9, 13),
               kind="dynamic_override")
    m.node(x, -548, z+5)
    m.node(x+216, -475, z+5)
    m.node(x+328, -749, z+5)
    m.finish()
