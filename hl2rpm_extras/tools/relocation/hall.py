"""The concourse, waiting room and allocation office at West Station.

Platform and street meet on the same datum. Windows flank the south doors.
There is enough street beyond them for the iron canopy and the descending
steps to be visible. Their setting out is shared with the outdoor BSP.
"""
from __future__ import annotations

import math

from architecture import Surface, fit, out, sides, ND, CLIP
from civic import enamel
import rail_office
import hall_roof
from foundry import path as casting
from forecourt import seen_from_hall
from doorways import portal
from railway import (ASHLAR, BASE, BRICK, CEILING, CORNICE, GRANITE, IRON, LIME,
                     NAVY, NEUTRAL, POST, PUBLIC, RUBBLE, STEEL, STONE,
                     TIMBER, WARM)

FRONT = -1152
SIDE_AXIS = 294
DATUM = 118
# The ashlar dado occupies one full 128 HU course, the moulded crown
# ends at the soffit. Keep the floor joints on the same 32 HU module.
CAPSTONE = Surface(CORNICE, sy=202*4 % 512)
HALL_TILE = "tile/tilefloor013a"
WOOD = "wood/woodfloor007a"
ARCHIVE = "plaster/plasterwall017a"


def hall_floor(entry):
    # One 32 HU joint at each side of the opening on both maps.
    return Surface(HALL_TILE, sy=(entry*4) % 512)


def entrance_floor(m, entry, start, end, base, backing):
    """The rebuilt stone surround sits flush with the old tile field.

    The solid slab continues beneath the insert. The narrow shoe scraper
    and the rubber mat meet in a steel rebate. A loose sheet on top of
    the floor would shimmer on the walk back from the booking windows.
    """
    if not (start <= entry and entry+160 < end and base < -8):
        raise ValueError("entry outside the floor slab")
    tile = sides(backing, top=hall_floor(entry))
    def slab(a, b, y0, y1):
        m.structural((a,y0,base), (b,y1,0), tile)
    # The outdoor wall reaches 32 HU into the hall. Keep the whole
    # reveal on world geometry so there is no path under the portal
    # windows through the detail floor. Use the same offset indoors.
    entry += 32
    slab(-992,992,start,entry)
    slab(-992,-96,entry,entry+128)
    slab(96,992,entry,entry+128)
    slab(-992,992,entry+128,end)
    m.structural((-96,entry,base), (96,entry+128,-8), backing)

    def inlay(a, b, lo, hi, finish):
        m.trim((a,entry+lo,-8), (b,entry+hi,0), sides(top=finish), 8)

    def course(a, b, lo, hi, finish):
        for left,right in ((a,b),(-b,-a)):
            inlay(left,right,lo,hi,finish)

    def paving(name):
        return Surface("tile/tilefloor010"+name, .125, .125, sy=entry*8 % 512)
    dark, light = paving("d"), paving("c")
    course(80,96,0,128,dark)
    inlay(-80,80,112,128,dark)
    course(48,80,0,80,light)
    inlay(-80,80,80,112,light)
    # The slotted iron stock texture is one 32 by 8 HU casting.
    inlay(-48,48,0,8,GRANITE)
    inlay(-48,48,8,16,fit("metal/metalgrate017a",128,32,repeats=3))
    course(46,48,16,80,STEEL)
    for y in (16,78):
        inlay(-46,46,y,y+2,STEEL)
    inlay(-46,46,18,78,Surface("props/rubberfloor004a",.125,.125,sy=entry*8 % 512))
    m.finish()


def segment(cx, base, rx, rz, i, n):
    """Integer setting out for the voussoirs, mullions and radial bars."""
    a = i * math.pi/n
    return cx-round(rx*math.cos(a)), base+round(rz*math.sin(a))


def batter(m, back, low, high, mat):
    """Three dressed bevels on a pier, returning square against the wall.

    Stations are (z, centre, half width, front). Keep each exposed face
    separate from the buried bearing. A single 16 HU lightmap across a
    flat lip can put every sample inside the masonry beneath it.
    """
    if (low[0] >= high[0] or min(low[2], high[2]) <= 0
            or (low[3]-back)*(high[3]-back) <= 0):
        raise ValueError("inverted pier or return")
    def course(z, x, half, y):
        return [(x-half, back, z), (x+half, back, z),
                (x+half, y, z), (x-half, y, z)]
    a, b = course(*low), course(*high)
    flanks = [[a[i], a[i+1], b[i+1], b[i]] for i in (1, 2, -1)]
    hidden = [a, b, [a[0], a[1], b[1], b[0]]]
    # Keep the grain running along the edge, even on the sloped sections.
    bevel = Surface(mat, align=True)
    m.detail.append(m.polyhedron(hidden+flanks, [ND,ND,mat]+[bevel]*3, 4))


def head(m, axis, face, inner, right, *, base=DATUM, rise=48, width=10, stones=12,
         outside=False, body=ASHLAR, dressed=False, bearing=None):
    """A segmental arch with a masonry spandrel and a pitched keystone.

    'right' is the signed depth into the masonry when seen from the room.
    The rectangular world opening stays simple for VIS.
    """
    t = m.trim
    def depth(a, b):
        return sorted((face+right*a, face+right*b))
    rim = [segment(axis, base, inner, rise, i, stones) for i in range(stones+1)]
    outer = [segment(axis, base, inner+width, rise+width, i, stones) for i in range(stones+1)]
    for i in range(stones):
        p, q = rim[i:i+2]
        u, v = outer[i:i+2]
        # The voussoirs are a course of their own. The recessed soffit
        # avoids the paper-thin feel of a window cut from a flat plane.
        m.detail.append(m.prism("xz", (p, q, (q[0], base+rise+width+4),
                                        (p[0], base+rise+width+4)), *depth(0, 22), body))
        mat = STONE if i%2 else LIME
        if dressed:
            # This is one belt of dressed stone. Use the plain field between
            # two mortar joints, with a single UV origin on all twelve faces.
            mat = Surface(STONE, .32, .32, sy=(88+(base+rise+width)/.32) % 512)
        m.detail.append(m.prism("xz", (p, q, v, u), *depth(-9, 0), mat, 8,
                                edge=STONE if dressed else None))
    m.detail.append(m.prism("xz", ((axis-7, base+rise-3), (axis+7, base+rise-3),
                                    (axis+10, base+rise+width+5),
                                    (axis-10, base+rise+width+5)), *depth(-12, -9), STONE, 8))
    for sign in (-1, 1):
        x = axis+sign*(inner+5)
        if bearing is None:
            lo, hi = depth(-11, 3)
            t((x-width, lo, base-7), (x+width, hi, base), STONE)
            continue
        back, offset, half, projection = bearing
        neck = axis+sign*(inner+offset)
        nose = face-11*right
        batter(m, back, (base-7, neck, half, back-projection*right),
               (base-3, x, width, nose), STONE)
        lo, hi = sorted((back, nose))
        t((x-width, lo, base-3), (x+width, hi, base), sides(STONE, bottom=ND), 4)
    if not outside:
        window(m, axis, inner, face, street=False)
    m.finish()


def window(m, axis, half, y, *, street):
    """One clear wired sheet, and a separate street-side distance fade.

    The street sees the actual arcades at short range. At the far end of
    the fade an opaque panel covers the entire rectangular portal, including
    the door recess. The cast ironwork stays in front of both layers.
    """
    side, sign = ("south", 1) if street else ("north", -1)
    bottom = 49 if axis else 32
    front = y-2 if street else y-22
    def pane(a, b, lo, hi, u, v, sx, sy):
        tex = Surface("glass/glasswindow008d", u, v, (sx-sign*(a if street else b)/u) % 512,
                      (sy+hi/v) % 128)
        m.trim((a, front-(0 if street else 2), lo), (b, front+(2 if street else 0), hi),
               sides(**{side: tex}), 8)
    x0, x1 = axis-half, axis+half
    # The pitched heads use the middle of a single pane.
    pane(x0, x1, DATUM+2, 166, 2*half/50, 46/108, 71, 9)
    m.trim((x0, front-(0 if street else 2), DATUM-4),
           (x1, front+(2 if street else 0), DATUM+2), IRON, 8)
    for a, b, n in ([(x0, x1, 6)] if axis else [(x0, -57, 2), (57, x1, 2)]):
        for lo, hi in ((bottom, 86), (86, DATUM-4)):
            pane(a, b, lo, hi, (b-a)/(64*n), (hi-lo)/128, 0, 0)
    m.prop(casting("fan"+str(half)), (axis, front, 0), 0 if street else 180, solid=0)
    if street:
        # The target brush must be separated from both the glass and
        # the plane of the portal. Solidity 1 leaves the button in charge.
        target = "ws_screen_"+("east" if axis > 0 else "west" if axis < 0 else "centre")
        opaque = fit("glass/glasswindow008a", 384 if axis else 512, 128)
        screen = m.brush((x0, y+8, bottom), (x1, y+10, 180),
                         sides(south=opaque), 16)
        m.entity("func_brush", targetname=target, solidity=1, disableshadows=1,
                 children=[screen])
        # Leave the three cuts on different planes within the reveal.
        # VBSP combines coplanar windings between the same two areas.
        depth = y + (13 if axis < 0 else 25 if axis > 0 else 19)
        aperture = m.brush((x0, depth, bottom), (x1, depth+2, 180), "tools/toolsareaportal")
        m.entity("func_areaportalwindow", target=target, PortalVersion=1,
                 FadeStartDist=352, FadeDist=832, TranslucencyLimit=0, children=[aperture])


def stone_flight(m, datum, left, right, *, side=0):
    """Seven risers from the pavement. Datum is the top edge along Y,
    or along X when side=+1 or -1. One texel grid follows the chamfer."""
    stone = "stone/stonestair001a"
    plane = "xz" if side else "yz"
    run = side or -1
    scale = -run*.25
    for step in range(6):
        back = datum+run*step*14
        h = -6-step*6
        lip = back+run*13
        toe = back+run*14
        # Surface.align puts the V axis along the inclined face.
        top = Surface(stone, scale, scale, sy=(back/scale+3) % 128, rotate=bool(side))
        chamfer = (h-run*lip)/math.sqrt(2)
        slope = Surface(stone, scale, scale, sy=(chamfer/.25+55) % 128,
                        align=True, rotate=bool(side))
        front = Surface(stone, sy=((h-1)/.25+55+4*math.sqrt(2)) % 128)
        section = [(toe, -48), (back, -48), (back, h), (lip, h), (toe, h-1)]
        m.detail.append(m.prism(plane, section, left, right, ND, 8,
                                edge=(front, ND, ND, top, slope)))
    # This continuous face is only for player motion over the nosings.
    foot = datum+run*84
    m.detail.append(m.prism(plane, [(foot, -42), (datum, -5), (datum, 0), (foot, -36)],
                            left+1, right-1, CLIP))


def street_steps(m, y, sign):
    """Turn the walk along the old elevation into either side street."""
    x = 992*sign
    stone_flight(m, x, y-289, y-164, side=sign)
    # Side kerbs hold back the made ground. Splay their tops down to
    # the street. The foot of the guard lands directly on the sidewalk.
    for ya, yb in ((y-304, y-289), (y-164, y-149)):
        section = [(x, -48), (x+sign*84, -48), (x+sign*84, -35), (x, 1)]
        m.detail.append(m.prism("xz", section, ya, yb, STONE, 12))
        m.prop(casting("return_rail"), (sign*986, (ya+yb)/2, 0), 0 if sign > 0 else 180)
    a, b = sorted((sign*982, sign*992))
    m.trim((a, y-322, -48), (b, y-304, 3), STONE)
    m.finish()


def landing(m, y, *, view=False):
    """Same porch on both sides of the level change. Keep the flight clear."""
    b, t = m.structural, m.trim
    nose = y-304
    stone = "stone/stonestair001a"
    # A continuous top datum meets the granite at the back of the flight.
    # The south face of the landing is the last (seventh) visible riser.
    riser = Surface(stone, sy=58)
    b((-992, nose, -48), (992, y-32, 0),
      sides(BASE, south=riser, west=riser, east=riser, top=GRANITE))
    for x in (-159, 159):
        m.prop(casting("porch"), (x, y-203, 0))
    m.prop(casting("marquise"), (0, y, 0), solid=0)
    m.prop("props_c17/light_domelight02_on", (0, y-92, 210), solid=0)
    m.prop(casting("booking_name"), (0, y-246, 199), solid=0)
    m.finish()
    stone_flight(m, nose, -189, 189)
    for sign in (-1, 1):
        x0, x1 = sorted((sign*189, sign*214))
        t((x0, y-397, -48), (x1, nose, 1), STONE)
        t((x0-2, y-400, 1), (x1+2, y-297, 8), STONE)
        a, c = sorted((sign*214, sign*982))
        t((a, y-322, -48), (c, y-298, 1), RUBBLE)
        t((a, y-324, 1), (c, y-296, 4), STONE)
        for u in range(a+96, c, 192):
            m.prop(casting("baluster"), (u, y-310, 4))
        if not view:
            street_steps(m, y, sign)
        m.finish()
    if view:
        b((-992, nose, -112), (992, y-32, -48), ND)


def street_front(m):
    b, t, y = m.structural, m.trim, FRONT
    # Three structural openings with stone returns. The south wall is
    # 32 HU thick. The door recess lies 8 HU ahead of its backing.
    b((-960, y-32, 180), (960, y, 352), sides(BRICK, north=CAPSTONE))
    a = -960
    for cx, half in ((-SIDE_AXIS, 87), (0, 112), (SIDE_AXIS, 87)):
        x0, x1 = cx-half, cx+half
        b((a, y-32, 0), (x0, y, 180), STONE)
        a = x1
        if cx:
            b((x0, y-32, 0), (x1, y, 43), RUBBLE)
            t((x0-15, y-34, 43), (x1+15, y+11, 49), STONE)
        else:
            b((-57, y-32, 0), (57, y-8, 114), STEEL)
            t((-57, y-13, 114), (57, y-8, 118), STEEL)
            portal(m, "station", "westexit", "north", distance=118)
            m.prop(casting("latch"), (0, y, 0), 180, solid=0)
            for a0, a1 in ((x0, -57), (57, x1)):
                t((a0, y-18, 0), (a1, y-14, 32), NAVY)

        for x in (x0-5, x1+5):
            t((x-6, y, 39), (x+6, y+8, DATUM-7), STONE)
            t((x-9, y, 0), (x+9, y+13, 35), sides(RUBBLE, top=ND))
            batter(m, y, (35,x,9,y+13), (39,x,6,y+8), STONE)
        head(m, cx, y, half, -1, body=STONE, dressed=True, bearing=(y,5,6,8))
    b((a, y-32, 0), (960, y, 180), STONE)
    for a, c in ((-559, -444), (-404, -188), (-148, 148), (188, 404), (444, 559)):
        t((a, y, 185), (c, y+8, 194), CORNICE)
    landing(m, y, view=True)
    m.finish()
    seen_from_hall(m, y)


def fixed(m, model, at, yaw=0, *, solid=6, **settings):
    """Only for fittings with prop_data that disallows prop_static."""
    m.prop(model, at, yaw, solid=solid, kind="dynamic_override",
           fademindist=680, fademaxdist=960, DisableBoneFollowers=int(not solid),
           disableshadows=int(not solid), **settings)


def counter_press(m):
    """Keep the use ray to Zora above the plunger. The desk blocks the hull."""
    import file_press
    # The animation issues the input exactly at bottom dead centre. Only
    # the paper changes. Restoring a save must never play either sequence.
    m.prop(file_press.MODEL+".mdl", (554, -832, 42), -90, kind="dynamic",
           solid=0, name="ws_press", DefaultAnim="idle", DisableBoneFollowers=1,
           body=0, fademindist=920, fademaxdist=1120, events=[
               out("OnUser1", "!self", "SetBodyGroup", 2),
               out("OnUser2", "!self", "SetBodyGroup", 3)])


def records(m):
    """The files pass from the active tray on the left to the terminal on the right."""
    t = m.trim
    # The disused window keeps the old clothes cupboard. Indexes and
    # active transfers have moved to the cabinet and the sorter behind Zora.
    m.prop("props_interiors/furniture_cabinetdrawer02a", (758, -682, 39.02), 180)
    for y in (-977, -951):
        fixed(m, "props_wasteland/controlroom_filecabinet002a", (758, y, 35.25), 180)
    fixed(m, "props_wasteland/controlroom_filecabinet001a", (756, -951, 84.42), 180)
    m.prop(casting("sorting_frame"), (775.5, -820, 87), 90, solid=0)
    # The broad terminal desk was carried in through the old office door.
    # Actual desk top z=33.38 and rear x=773.03. The kneehole stays open.
    fixed(m, "props_wasteland/controlroom_desk001a", (753, -849, 16.62), 180)
    fixed(m, "props_lab/filecabinet02", (751, -794, 48.41), 180)
    for j, file in enumerate(("blue", "graylabel01a", "redlabel", "graylabel01b", "greenlabel")):
        fixed(m, "props_lab/binder"+file, (750, -802+j*3.97, 63.71), 180, solid=0)
    # The papers on the desk are still waiting for a pigeonhole. The
    # same register is also kept at the sorting office across the tracks.
    for y in (-832, -807):
        t((736, y, 33.4), (768, y+1, 50), STEEL)
    for z in (39, 49):
        t((736, -831, z), (768, -807, z+1), STEEL)
    fixed(m, "props_c17/paper01", (748, -817, 34.96), -5, solid=0)
    fixed(m, "props_lab/clipboard", (742, -852, 33.5), 169, solid=0)
    fixed(m, "props_lab/monitor02", (758, -892, 33.5), 172, solid=0)
    fixed(m, "props_c17/computer01_keyboard", (739, -889, 33.43), 176, solid=0)
    fixed(m, "props_c17/chair_stool01a", (704, -882, 0), 194)
    # Filing and allocations share a fused supply. The wire leaves the
    # metal enclosure above the desk and goes behind the CRT.
    m.prop("props_lab/powerbox02d", (770.5, -927, 58), 180, solid=0)
    m.entity("move_rope", (768, -927, 53), targetname="ws_crt",
             NextKey="ws_crt_rear", Slack=106, Type=0, Width=.81, Subdiv=2,
             RopeMaterial="cable/cable", Collide=0)
    m.entity("keyframe_rope", (766, -896, 45), targetname="ws_crt_rear",
             Type=0, Width=.81, RopeMaterial="cable/cable")
    m.finish()
    # A faded Civil Protection handbill on the public-facing return.
    # Keep the drawers, mail rack and indicator clock readable.
    t((775, -762, 32), (776, -710, 136),
      sides(WOOD, west=fit("props/paperposter002b",256,512)), 8)
    fixed(m, "props_junk/cardboard_box001a", (751, -752, 12), 174, solid=0)
    fixed(m, "props_c17/paper01", (754, -755, 25.58), 83, solid=0)
    # Payment desk, superseded by the transfers counter. The register
    # faces the clerk side of the masked bay. The loose stack is where
    # applications were filled out, clear of the shutter and stiles.
    fixed(m, "props_c17/cashregister01a", (576, -711, 54.46), -89, solid=0)
    fixed(m, "props_c17/paper01", (547, -737, 43.57), -81, solid=0)
    fixed(m, "props_lab/desklamp01", (576, -863, 51), -166, solid=0)
    fixed(m, "props_junk/garbage_coffeemug001a", (570, -808, 44.9), 113, solid=0)
    counter_press(m)


def service_ledge(m, a, b, front, back):
    """One board datum for the centre writing desk and both raised wings."""
    board = "open" if front == 545 else "left" if a == -800 else "right"
    oak = "city27/rail/deck_"+board
    # Hammer orients top faces along +X. The timber and the writing wear
    # run the length of the desk, from north to south.
    top = Surface(oak, fit=(1024,256), rotate=True)
    grain = Surface(oak, sy=212, fit=(1024,37), period=(1024,256))
    end = Surface(oak, sx=159, sy=189, fit=(211,45), period=(1024,256))
    # The worn front rolls over a narrow black strip at the knee.
    section = [(front+1, 37), (back, 37), (back, 42), (front+2, 42),
               (front, 41), (front, 38)]
    m.detail.append(m.prism("xz", section, a, b, end, 4,
                            edge=[STEEL, grain, top, STEEL, grain, STEEL]))


def allocation(m):
    """The three original ticket windows converted to a single housing desk."""
    b, t = m.structural, m.trim
    # The frame carries the opening. The solid posts do the blocking behind
    # the joinery. Keep the upper course clear of the back wall.
    for a, c in ((-1152, -1044), (-620, -512)):
        b((560, a, 0), (960, c, 128), ASHLAR)
        b((560, a, 128), (960, c, 202), CAPSTONE)
    b((560, -1044, 145), (776, -620, 202), sides(CAPSTONE, bottom=CEILING))
    b((776, -1044, 0), (960, -620, 202), ARCHIVE)
    b((560, -1044, 0), (580, -620, 37), WOOD)
    b((560, -1044, 108), (580, -620, 145), WOOD)
    for centre in (-1036, -900, -764, -628):
        a, c = max(-1044, centre-14), min(-620, centre+14)
        b((560, a, 42), (580, c, 108), WOOD)
        m.prop(casting("jamb"), (560, centre, 0), solid=0)
    # A municipal poster still faces the queue at the closed shutter.
    m.entity("infodecal", (560, -1091, 97), texture="decals/decalposter014a")
    t((546, -1049, 0), (560, -615, 6), IRON)
    # Retreat eight units in the centre for the clerk's hull. The height
    # and position leave room for the full stroke of the validator.
    service_ledge(m, -1053, -864, 537, 588)
    service_ledge(m, -864, -800, 545, 580)
    service_ledge(m, -800, -611, 537, 588)
    t((547, -1049, 108), (560, -615, 142), NAVY)
    t((539, -1052, 142), (560, -612, 145), WOOD)
    t((536, -1055, 145), (560, -609, 149), STONE)
    m.finish()
    for i, y in enumerate((-696, -832, -968), 1):
        m.prop(casting("teller"), (560, y, 0), solid=0)
        # The glass sits *behind* its mouldings. Keep the outer and inner
        # faces of each sidelight in register with the leading.
        for side in (-1, 1):
            lo, hi = sorted((y+32*side, y+54*side))
            glazing = "glass/glasswindow008d"
            def pane(a):
                return Surface(glazing, (hi-lo)/63, 66/128, (a+64*(i-1)) % 512, 108*128/66)
            t((560, lo, 42), (562, hi, 108),
              sides(IRON, west=pane(hi*63/(hi-lo)), east=pane(-lo*63/(hi-lo))), 8)
        m.finish()
    rail_office.signs(m, -832)
    rail_office.shutters(m, -832)
    rail_office.line(m, -832)
    m.finish()
    records(m)
    m.prop("props_c17/light_domelight02_on", (667, -828, 145), solid=0)
    m.lamp((676, -831, 108), (233, 227, 207), 60, 225)
    # The serving aperture faces west. The low bounce from the glass
    # above the ledge reaches people waiting at the closed shutters too.
    m.lamp((448, -850, 78), (230, 220, 199), 14, 161)
    m.node(612, -830, 6, zone="allocation_counter")
    m.node(657, -694, 6, zone="allocation_counter")
    m.node(657, -965, 6, zone="allocation_counter")
    m.node(483, -832, 6)
    m.finish()

def waiting(m):
    """An unheated waiting area by the station phones, opposite the desk."""
    t = m.trim
    for start, end in ((-1151, -958), (-837, -553)):
        t((-560, start, 0), (-555, end, 39), RUBBLE)
        t((-560, start, 38), (-552, end, 44), CORNICE)
        t((-560, start, 0), (-553, end, 8), STONE)
        t((-560, start, 139), (-552, end, 151), STONE)
    # Civil Protection uses the side of the public call point for
    # reporting. One remaining poster on a stripped bill board.
    t((-560,-1084,46), (-558,-981,136),
      sides(TIMBER,east=fit("props/paperposter008a")), 8)
    t((-558,-1041,50), (-557.5,-1001,130),
      sides(east=fit("props/paperposter001b",256,512)), 8)
    # Street phones. Only the first retains a handset.
    for x in (-511, -463):
        base = (x, -1128, 36.25)
        m.prop(POST+"payphone001a", base, 90)
        if x == -511:
            from cradle import receiver, DEAD, MOTION
            receiver(m,base,90,"ws_receiver","ws_payphone")
            m.entity("func_button", (x, -1116, 51), targetname="ws_payphone",
                     spawnflags=1025, sounds=0, wait=1.6, ResponseContext=MOTION+",rpm_control:Telephone",
                     children=[m.brush((x-10, -1119, 34), (x+10, -1115, 68), "tools/toolsinvisible")],
                     events=[out("OnPressed", "ws_receiver_lift", "Open"),
                             out("OnPressed", "ws_receiver_lift", "Close", delay=DEAD)])
    # Both coin sets say Phone already. At eye level the lit directory
    # and the cut lead on the left tell the two instruments apart.
    m.prop(casting("booking_exchange"), (-487, FRONT, 0), solid=0,
           fademindist=849, fademaxdist=1160)
    m.prop("props_c17/light_domelight02_on", (-487, -1118, 82), solid=0)
    m.lamp((-487, -1115, 70), NEUTRAL, 13, 121)
    t((-500, -1152, 42), (-474, -1149, 62), IRON)
    enamel(m, "extension", (-487, -1148, 52), "north", 24, 18, thickness=1)
    # Back-to-back seats form an island. Leave 96 HU for the line to
    # the parcels door, plus a direct route to the foot of the stair.
    for y in (-637, -745):
        m.prop(POST+"bench_indoor001a", (-531, y, 18.5), 0)
    # Keep the second lectern clear. The bin backs against the left
    # pier instead of occupying the stance at the north end.
    m.prop(POST+"trashcan_indoor001b", (-213, -701, 20))
    import shift_case
    # The catches face into the room. A complete opening clears the
    # telephone column. Only the tray, beneath the hinge, blocks use.
    base = (-464, -1103, -shift_case.frame.Z0*shift_case.SCALE)
    m.prop(shift_case.MODEL+".mdl", base, 180, solid=0, kind="dynamic",
           name="ws_left_case", DefaultAnim="idle", body=1, DisableBoneFollowers=1,
           fademindist=1010, fademaxdist=1280,
           events=[out("OnUser1", "!self", "SetBodyGroup", 0)])
    m.entity("func_button", (-464, -1103, 5), targetname="wq_bag",
             spawnflags=shift_case.USABLE, wait=shift_case.RESET, sounds=0,
             children=[m.brush((-478, -1112, 0), (-450, -1094, 10), "tools/toolsinvisible")])
    for x in (-205, -131):
        m.prop(POST+"bench_indoor001a", (x, -836, 18.5), 180 if x < -168 else 0)
    from hall_desk import island
    island(m, FRONT+316)
    # The room has not been refitted since transfers took over the old
    # ticket desk. The route board is being used for civic notices.
    t((-558, -803, 58), (-550, -587, 130), WOOD)
    enamel(m, "ledger", (-547, -696, 95), "east", 202, 62, thickness=4)
    # The return is the same casting as the one on the stair. Turn
    # the complete assembly back into the hall. Its lower ferrule lands
    # on the two-unit skirting and the upper one clears the sill.
    for x in (-SIDE_AXIS, SIDE_AXIS):
        origin = (x, FRONT+12, 18.25)
        fixed(m, "props_c17/furnitureradiator001a", origin, 90)
        m.prop(casting("heating_return"), origin, 180, solid=0,
               fademindist=680, fademaxdist=960)
        t((x-83, FRONT, 0), (x+83, FRONT+2, 8), STONE)
    m.finish()


def ticket_hall(m):
    allocation(m)
    waiting(m)
    arcade(m, FRONT)


def platform_guide(m, entry):
    """Suspended over the inner wicket, visible from both sides of the glass."""
    y = entry+618
    enamel(m, "platforms", (0, y, 168), "south", 156, 32, thickness=6)
    for x in (-60, 60):
        m.trim((x-2, y, 184), (x+2, y+5, 202), IRON)


def arcade(m, entry, *, reveal=0):
    """Shared roof loads and lamp positions, measured from the door leaf.

    The hall on the opposite side of the glass has no collision or AI.
    Leave space for the thicker external face on the square side.
    """
    t = m.trim
    inner, near, far = entry+reveal, entry+168, entry+468
    for x in (-424, -168, 168, 424):
        for y, yaw, side in ((far, 180, -1), (near, 0, 1)):
            m.prop(casting("pier"), (x, y, 0), yaw, solid=0 if reveal else 6)
            # Stock bearing at local y=-48, z=78..184. The pier provides
            # a 20 HU wide bed at +13 on its axis, the beam starts at 184.
            m.prop(POST+"ceiling_arch001a", (x, y+side*(13+48), 131), yaw, solid=0)
        t((x-20, inner, 184), (x+20, entry+600, 202), STONE)
        t((x-19, inner, 23), (x+19, inner+19, 164), STONE)
        t((x-23, inner, 0), (x+23, inner+23, 19), sides(RUBBLE, top=ND))
        batter(m, inner, (19,x,23,inner+23), (23,x,19,inner+19), STONE)
        batter(m, inner, (164,x,19,inner+19), (170,x,24,inner+24), STONE)
        t((x-24, inner, 170), (x+24, inner+24, 184), sides(STONE, bottom=ND))
    for y in (far, near):
        for a, c in ((-560, -444), (-404, -188), (-148, 148), (188, 404), (444, 560)):
            t((a, y-10, 188), (c, y+10, 202), STONE)
            t((a, y-14, 182), (c, y+14, 188), CORNICE)
        m.finish()
    # Preserve the single sightline to the gates. The arriving
    # passenger already sees TRAINS over the inner opening, so there
    # is no second fingerboard in front of it. The exit plate is on
    # the stone return beside the door at the height of a standing eye.
    m.prop(casting("booking_span"), (0,near,132), solid=0)
    if not reveal:
        rail_office.control(m, inner+20, 80, "plaza", x=-168)
    y = entry+hall_roof.AXIS
    hall_roof.lantern(m, entry)
    for x in (-294, 294):
        t((x-5, y-4, 178), (x+5, y+4, 202), STEEL)
        m.prop("props_c17/light_industrialbell01_on", (x, y, 178), solid=0)
        m.lamp((x, y, 129), (255, 210, 160), 140, 288)
    for x in (-293, 293):
        m.prop("props_c17/light_domelight02_on", (x, entry+539, 202), solid=0)
        m.lamp((x, entry+534, 155), WARM, 95, 246)
    for x in (-115, 115):
        m.prop("props_c17/light_cagelight01_on", (x, inner+8, 104), 90, solid=0)
        m.lamp((x, inner+63, 103), PUBLIC, 80, 187)
    m.finish()
