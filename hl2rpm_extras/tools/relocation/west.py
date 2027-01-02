"""West Station, City 27. The arrival line runs from north to south.

Horizontal datum z=0 is the platform surface. Incoming tracks terminate at
the concourse. Rail heads sit 64 HU below the platform. The transverse
railway ribs have a 1,136 HU clear span. The building is laid out on a
256 HU portal bay with a half bay for stonework and windows.
"""
from __future__ import annotations

from architecture import (District, Surface, fit, sides, out, vec, ND, SKY,
                          CLIP, NPC_CLIP, BLACK, TRIGGER)
from doorways import portal
from relief_train import relief_train
from civic import enamel, rail, stairs, skyline
import math

from railway import (STONE, ASHLAR, RUBBLE, CORNICE, LIME, BRICK, IRON, STEEL, ZINC,
                     NAVY, WHITE, GRANITE, SLABS, TILES, CONC, BASE, CMU, PLASTER,
                     CEILING, TRIM, TIMBER, BALLAST, RAIL, CURB, STATION, GLAZING,
                     FANLIGHT, POST, IRONWORK, WARM, NEUTRAL, PUBLIC)
import hall_roof
from hall import CAPSTONE, FRONT, entrance_floor, fixed, street_front, ticket_hall
from forecourt import seal
from west_bond import bonded_store, impounded_cart, old_claims
from foundry import path as casting


GALLERY_DOOR = (-432, -295)


def pair(sign, a, b):
    return (a, b) if sign == 1 else (-b, -a)


def ground(m):
    # Brick substructure and rail trenches are structural. Coping, rails,
    # sleepers and kerbs do not create visleaves.
    b, t = m.structural, m.trim
    entrance_floor(m, FRONT, -1184, -512, -112, ND)
    b((-992, -512, -112), (992, -16, 0), sides(top=SLABS, north=CONC))
    b((-224, -16, -112), (224, 2272, 0), sides(top=GRANITE, west=BASE, east=BASE))
    for s in (-1, 1):
        a, c = pair(s, 368, 992)
        b((a, -16, -112), (c, 2272, 0), sides(BASE, top=SLABS))
        a, c = pair(s, 224, 368)
        b((a, -16, -112), (c, 2272, -80), sides(top=Surface(BALLAST, .21, .21)))
        # Keep a hard, worn light edge in the sun as well as the shade.
        # The pale band replaces the inner 4 HU of the coping. It ends
        # before the piers, well past the last usable length of track.
        for start, end, mat in ((201, 205, WHITE), (205, 224, CURB),
                                (368, 387, CURB), (387, 391, WHITE)):
            l, r = pair(s, start, end)
            t((l, -16, 0), (r, 1946, 2), mat)
        for start, end in ((201, 224), (368, 391)):
            l, r = pair(s, start, end)
            t((l, 1946, 0), (r, 2240, 2), CURB)
        x = s*296
        for rail in (-32, 32):
            u = x+rail
            t((u-3, -14, -74), (u+3, 2240, -66), Surface(RAIL, .25, .25, rotate=True))
            t((u-3, -14, -66), (u+3, 2240, -64), IRON)
        for y in range(-8, 2228, 26):
            t((x-50, y, -80), (x+50, y+9, -74), TIMBER, 32)
        # Low bumping blocks have separate cast iron stops.
        for rail in (-32, 32):
            m.girder("yz", (7, -64), (51, -29), x+rail-4, x+rail+4, 6, STEEL)
            t((x+rail-4, 48, -64), (x+rail+4, 56, -29), IRON)
        t((x-49, 49, -35), (x+49, 57, -23), TIMBER)
        m.prop(POST+"trackends01", (x, 61, -29), 180, solid=0)
        m.finish()
    # The original dark transfer mosaic now carries paired white stops.
    # Each mark replaces the tile beneath it, including in oblique views.
    mosaic = Surface("tile/tilefloor010d", .25, .25, sy=-155*4)
    for x0, x1 in ((-543, -252), (-246, 246), (252, 543)):
        stops = (-248, -208, -168) if x0 == -246 else ()
        edge = -283
        for y in stops:
            t((x0, edge, 0), (x1, y, 1), mosaic)
            for a, c in ((x0, -45), (-25, 25), (45, x1)):
                t((a, y, 0), (c, y+3, 1), mosaic)
            for x in (-35, 35):
                t((x-10, y, 0), (x+10, y+3, 1), WHITE)
            edge = y+3
        t((x0, edge, 0), (x1, -155, 1), mosaic)
        for y in (-288, -155):
            t((x0, y, 0), (x1, y+5, 1), STEEL)
    for x in (-249, 249):
        t((x-3, -288, 0), (x+3, -150, 1), STEEL)
    m.finish()


def outside(m):
    # Seal at the built perimeter. The sky beyond the iron roof and
    # the uncovered end of the tracks share a continuous sun direction.
    b = m.structural
    seal(m, FRONT)
    b((-1008, FRONT-32, 752), (1008, 2288, 768), SKY, 64)
    b((-1008, 2272, -112), (1008, 2288, 752), SKY, 64)
    for s in (-1, 1):
        a, c = pair(s, 992, 1008)
        b((a, FRONT-32, -112), (c, 2272, 752), SKY, 64)
        a, c = pair(s, 960, 992)
        b((a, -1184, 0), (c, 2272, 367), BRICK, 32)
    viaduct(m)
    street_front(m)
    m.finish()


def iron_and_glass(m):
    # The iron half-ribs seat at z=114. Their outer upper corners are
    # (±568,374) and their apex is (0,590). The end sections are open
    # to daylight. A pair of glazed lights either side of the ridge
    # illuminates the concourse. Opaque wings shelter the carriages.
    b, t = m.structural, m.trim
    for y in range(-512, 1537, 256):
        for s in (-1, 1):
            x = s*568
            m.prop(POST+"ceiling_truss001a", (s*284, y, 352),
                   0 if s < 0 else 180, solid=0)
            # Iron shoes are stepped, with the post continuing to the
            # spring line of the lateral arches.
            m.prop(casting("shed_standard"), (x, y, 0))
            t((x-11, y-10, 114), (x+11, y+10, 268), IRON)
            t((x-14, y-14, 260), (x+14, y+14, 276), STEEL)
            if y not in (-512, 1536):
                m.prop(POST+"column_arch001a", (x, y+128, 244), 0, solid=0)
        m.finish()

    def pitch(x):
        return 590 - abs(x)*216/568

    for s in (-1, 1):
        a, c = pair(s, 563, 573)
        t((a, -530, 297), (c, 1552, 310), IRON)
        for length in (40, 160, 280, 432):
            x = s * length
            hi = pitch(x)
            t((x-4, -522, hi-10), (x+4, 1546, hi+14), IRON)
        for x0, x1, finish in [(9, 40, ZINC), (40, 280, GLAZING), (280, 590, ZINC)]:
            l, r = pair(s, x0, x1)
            lo, hi = pitch(l)+6, pitch(r)+6
            sky_panel = finish == GLAZING
            # The sloping light measures 257 by 2048. Two complete
            # industrial lights fit its width and meet at the central
            # purlin. Sixteen rows meet the eight 256-unit roof bays.
            surf = (fit(finish, repeats=2, vtiles=16) if sky_panel else
                    Surface(finish, .25, .25, align=True))
            coords = [(l, lo), (r, hi), (r, hi+5), (l, lo+5)]
            # A glazing surface is only shaded once. Side faces terminate
            # in opaque purlins. Glass never seals the hull.
            pan = Surface("metal/metalroof002a", .25, .25, align=True)
            edges = [ND, surf, ND, ND if sky_panel else pan]
            solid = m.prism("xz", coords, -512, 1536, ND, 32, edges)
            m.detail.append(solid)
        m.finish()
    # The ridge flange bears on the joint of the original half-trusses.
    t((-11, -530, 588), (11, 1552, 612), STEEL)
    for y in (-256, 256, 768, 1280):
        # Tension rods along alternate ribs with a hanger at midspan.
        t((-561, y-2, 349), (561, y+2, 353), IRON, 32)
        # The bottom chord of ceiling_truss001a is at 480 here.
        t((-2, y-2, 353), (2, y+2, 481), IRON, 32)
    m.finish()


def side_arcades(m):
    t, b = m.trim, m.structural
    for s in (-1, 1):
        front = "east" if s == -1 else "west"
        a, c = pair(s, 600, 944)
        b((a, -254, 200), (c, 1536, 214), sides(ZINC, bottom=CEILING))
        a, c = pair(s, 600, 624)
        # Interrupt the lower wall only for the platform services entrances.
        start, end = GALLERY_DOOR if s > 0 else (-432, -336)
        for y0, y1 in [(-512, start), (end, 66), (190, 1536)]:
            b((a, y0, 0), (c, y1, 128), ASHLAR)
        # One continuous course beneath the high lights. Tiling the
        # dado a second time put the plinth over the door heads.
        b((a, -512, 128), (c, 1536, 200), STONE)
        # Arcade offices have an inner return wall behind each door.
        a, c = pair(s, 624, 960)
        for y0, y1 in ((-512, -496), (-270, -246), (20, 36), (224, 248), (1520, 1536)):
            b((a, y0, 0), (c, y1, 200), PLASTER)
        # Reveal, cast-iron lintel, sill, trim and glazed upper band.
        for y in range(-512, 1536, 256):
            mid = y+128
            for l, r, z0, z1, mat in (
                (590, 616, 208, 224, IRON), (590, 616, 352, 372, IRON),
                (594, 609, 224, 352, fit(STATION+"003a", repeats=2)),
            ):
                if mid == -384:
                    # Let the zinc stair roof bed against the end lintel.
                    # The outer wing of this flange lies above the roof.
                    if z0 < 352:
                        continue
                    a, c = pair(s, 600, r)
                    t((a, y, 366), (c, y+256, z1), IRON)
                    r = 600
                elif z0 == 208:
                    # This angle sits on the zinc roof at +214. A full
                    # rectangle leaves two 16 by 6 coplanar end faces
                    # visible from the inspection path at y=1536.
                    a, c = pair(s, 600, r)
                    t((a, y, 214), (c, y+256, z1), IRON)
                    r = 600
                a, c = pair(s, l, r)
                t((a, y, z0), (c, y+256, z1), sides(**{front: mat}) if z0 == 224 else mat)
            for off in (0, 128):
                if mid == -384:
                    continue
                a, c = pair(s, 585, 608)
                t((a, y+off-4, 224), (c, y+off+4, 352), STEEL)
            if mid not in (-384, 128):
                a, c = pair(s, 592, 600)
                t((a, mid-90, 40), (c, mid+90, 169),
                  sides(RUBBLE, **{front: fit(STATION+"002f")}))
                # Give the ironwork a real return at oblique angles.
                # Keep collision on the brush frame under the model.
                m.prop(casting("platform_sash"), (s*592, mid, 40),
                       90 if s > 0 else -90, solid=0)
                # The rounded foot projects 7 HU towards the platform. Leave
                # a three-unit drip beyond it, even on the nearest LOD.
                a, c = pair(s, 582, 600)
                t((a, mid-98, 31), (c, mid+98, 40), STONE, 8)
                a, c = pair(s, 592, 600)
                t((a, y, 0), (c, y+256, 31), RUBBLE, 8)
            elif mid == 128 and s < 0:
                b((-640, 66, 0), (-624, 190, 128), BRICK)
                for a, c in ((66, 71), (185, 190)):
                    t((-624, a, 0), (-600, c, 128), ASHLAR)
                t((-624, 71, 118), (-600, 185, 128), ASHLAR)
                portal(m, "station", "baggage", "east", distance=125)
                m.lamp((-516, 125, 104), WARM, 65, 202)
            elif mid == 128:
                bonded_store(m)
            m.finish()
        a, c = pair(s, 586, 600)
        t((a, -512, 173), (c, 1536, 188), STONE)
        a, c = pair(s, 593, 600)
        t((a, -512, 188), (c, 1536, 200), RUBBLE)
        a, c = pair(s, 560, 605)
        t((a, -521, 369), (c, 1545, 380), IRON)
        # The two lattice poles stand outside the last bay. Keep their
        # shoes clear of the ashlar piers and the retaining wall.
        a, c = pair(s, 622, 960)
        b((a, 1536, 0), (c, 1976, 252), BRICK)
        a, c = pair(s, 609, 622)
        for z0, z1, mat in ((0, 32, RUBBLE), (32, 35, STONE), (238, 252, ASHLAR)):
            t((a, 1536, z0), (c, 1976, z1), mat)
        for y in (1588, 1880):
            a, c = pair(s, 603, 622)
            t((a, y-17, 35), (c, y+17, 224), ASHLAR)
            a, c = pair(s, 600, 622)
            t((a, y-20, 224), (c, y+20, 238), STONE)
        m.finish()


def end_glass(m, y, bottom, north):
    # The clock end has iron spandrels above a fan of ten panes.
    # Panes share the roof pitch. Opaque mullions are solid even in
    # sections where the glass has been broken.
    face = "north" if north else "south"
    t = m.trim
    # Centre a mullion on each 112-unit bay.
    surface = Surface(GLAZING, 112/512, 112/512, sy=319*512/112)
    for s in (-1, 1):
        for i in range(5):
            l, r = pair(s, i*112, (i+1)*112)
            def height(x):
                return round(590-abs(x)*216/568)
            m.detail.append(m.prism("xz", [
                (l, bottom), (r, bottom), (r, height(r)), (l, height(l)),
            ], y-2, y+2, surface, 32, ND))
            x = (i+1)*112*s
            t((x-5, y-8, bottom), (x+5, y+8, height(x)), IRON, 24)
        # Close the end of the shed at the same pitch as the roof. The old
        # rake dropped too steeply, leaving a line of sky below the zinc.
        m.girder("xz", (s*560, 378), (0, 591), y-9, y+9, 16, STEEL)
        # The last mullion ends at 560. The return wall is at 600. Seat
        # the flashing on the ticket roof, or on the cap of the open end
        # post over the tracks. Keep it behind the cast ironwork and clear
        # of the gallery's public and staff stair landings.
        if north and s < 0:
            # The escape stair's stone return already fills the outer
            # 24 units up to its coping. Cut around it on both axes.
            t((-576, y-7, 224), (-560, y, 326), sides(IRON, top=ND, bottom=ND, west=ND))
            t((-600, y-7, 326), (-560, y, 369), sides(IRON, top=ND, bottom=ND))
        else:
            a, c = pair(s, 560, 600)
            back = y-7 if north else y
            t((a, back, 224 if north else 276), (c, back+7, 369),
              sides(IRON, top=ND, bottom=ND if north else IRON))
    t((-6, y-9, bottom), (6, y+9, 589), IRON)
    t((-560, y-8, 357), (560, y+8, 366), IRON)
    t((-560, y-9, bottom-15), (560, y+9, bottom), IRON)
    m.finish()


def inspect_shed(bsp):
    """Check the interior faces of the as-built gables from the platform.

    A sealed sky hull can still hide a missing sheet at the eaves. Sample
    only the end frames, looking parallel to the rails. A pillar further
    along the shed must not be able to hide a gap at the end.
    """
    faces = [f for f in bsp.faces() if f.model == "world" and abs(f.normal[1]) > .999]

    def covers(f, x, z):
        # The BSP windings are convex. Accept either vertex order at a cut.
        poly = f.verts
        turns = [(q[0]-p[0])*(z-p[2]) - (q[2]-p[2])*(x-p[0])
                 for p, q in zip(poly, poly[1:]+poly[:1])]
        return max(turns) <= .01 or min(turns) >= -.01

    checks = 0
    for y, inside in ((-512, 1), (1536, -1)):
        frame = [f for f in faces if inside*f.normal[1] > .999
                 and abs(f.verts[0][1]-y) < 16]
        for s in (-1, 1):
            # Include both sides of the escape stair's stone return.
            low = 225 if y == -512 else 277
            test = [(x+.5, z+.5) for x in range(562, 600, 4)
                    for z in range(low, 369, 5)]
            test += [(x, 590-x*216/568+h) for x in range(12, 556, 8)
                     for h in (1, 5.5)]
            for x, z in test:
                if not any(covers(f, x*s, z) for f in frame):
                    raise ValueError(f"Daylight gap at train shed end x={s*x}, y={y}, z={z:.2f}")
                checks += 1
        if y > 0 and any(covers(f, 295, 96) or covers(f, -295, 96) for f in frame):
            raise ValueError("Train entrance blocked below the north gable")
    return {"end_samples": checks, "track_openings": 2}


def concourse(m):
    b, t = m.structural, m.trim
    # Ticket hall below the former railway directors' gallery.
    hall_roof.slab(m, FRONT, (-600, FRONT), (960, -512), 224, ZINC)
    hall_roof.curb(m, FRONT)
    for s in (-1, 1):
        a, c = pair(s, 560, 600)
        if s < 0:
            b((a, -1152, 0), (c, -964, 128), sides(ASHLAR, north=BRICK))
            b((a, -1152, 128), (c, -964, 202), sides(CAPSTONE, north=BRICK))
            b((a, -837, 0), (c, -512, 128), sides(ASHLAR, south=PLASTER))
            b((a, -837, 128), (c, -512, 202), sides(CAPSTONE, south=PLASTER))
            b((a, -964, 135), (c, -837, 202), CAPSTONE)

        for start, stop in ((174, 270), (458, 560)):
            a, c = pair(s, start, stop)
            b((a, -552, 0), (c, -512, 128), ASHLAR)
            b((a, -552, 128), (c, -512, 202), CAPSTONE)
        for start, stop in ((170, 274), (454, 555)):
            a, c = pair(s, start, stop)
            t((a, -512, 0), (c, -496, 35), RUBBLE)
            t((a, -512, 143), (c, -496, 158), STONE)
        a, c = pair(s, 270, 458)
        b((a, -552, 145), (c, -512, 202), STONE)
        for x in (170*s, 270*s, 458*s):
            t((x-9, -511, 0), (x+9, -491, 152), RUBBLE)
            t((x-13, -511, 144), (x+13, -487, 156), STONE)
    for x in (-130, 130):
        t((x-14, -512, 0), (x+14, -480, 186), IRON)
        t((x-17, -517, 0), (x+17, -477, 19), RUBBLE)
    # The balcony projects far enough to look down into the inspection lanes.
    t((-558, -512, 181), (558, -376, 194), IRON)
    t((-558, -512, 194), (558, -386, 202), "metal/metalfloor007a")
    t((-558, -386, 194), (558, -376, 202), STEEL)
    # Seven station castings fit between the ends of the two stairs.
    # The full toe plate continues onto the landings. The handrail stays
    # behind the split-flap board and clears the front of the stair return.
    t((-672, -398, 202), (672, -386, 205), STEEL, 8)
    for x in range(-576, 577, 192):
        m.prop(casting("baluster"), (x, -392, 205))
    # Low headroom over the gallery continues the iron grid.
    for x in (-416, -160, 160, 416):
        t((x-6, -518, 224), (x+6, -506, 306), STEEL)
    t((-560, -520, 300), (560, -504, 313), IRON)
    t((-560, -522, 224), (560, -518, 300), Surface(STATION+"003a", .18, .18))
    m.finish()
    end_glass(m, -512, 319, True)
    end_glass(m, 1536, 319, False)
    m.finish()


def landing_window(m):
    """Two steel lights over the low roof, centred on the staff stair.

    The west gable overlooks the zinc roof of the platform offices. Keep
    the depth of both reveals and leave the full width of the landing
    between the radiator and the stair. The top panes light the stair
    through the opening in the opposite wall.
    """
    b, t = m.structural, m.trim
    b((-960, -270, 200), (-600, -246, 240), PLASTER)
    b((-960, -270, 344), (-600, -246, 348), PLASTER)
    for a, c in ((-960, -872), (-664, -600)):
        b((a, -270, 240), (c, -246, 344), PLASTER)
    t((-872, -270, 240), (-664, -246, 244), STONE)
    t((-880, -281, 240), (-656, -270, 244), STONE)
    t((-872, -270, 340), (-664, -246, 344), IRON)
    # The 32 panes on each side retain their iron returns at grazing angles.
    for x in (-820, -716):
        for a, c in ((x-52, x-48), (x+48, x+52)):
            t((a, -270, 244), (c, -246, 340), STEEL)
        t((x-48, -255, 244), (x+48, -253, 340),
          sides(south=fit(GLAZING), north=fit(GLAZING)), 8)
        t((x-2, -266, 244), (x+2, -255, 340), IRON)
        for a, c in ((x-48, x-2), (x+2, x+48)):
            t((a, -264, 290), (c, -255, 294), IRON)
    for x in (-820, -716):
        origin = (x, -286, 220.25)
        fixed(m, "props_c17/furnitureradiator001a", origin, -90)
        m.prop(casting("heating_return"), origin, solid=0, fademindist=680, fademaxdist=960)
    # The stone skirting follows the room around the corner under the sill.
    for z, height, depth, mat in ((202, 8, 6, STONE), (210, 30, 4, RUBBLE)):
        t((-960, -270-depth, z), (-622, -270, z+height), mat)
        t((-960, -496, z), (-960+depth, -270-depth, z+height), mat)
        t((-622-depth, -386, z), (-622, -270-depth, z+height), mat)
    t((-960, -496, 240), (-952, -278, 244), CORNICE)
    t((-960, -278, 240), (-880, -270, 244), CORNICE)
    t((-656, -278, 240), (-622, -270, 244), CORNICE)
    t((-630, -386, 240), (-622, -278, 244), CORNICE)
    m.finish()
    from west_duty import office
    office(m)


def staff_string(m):
    """Stone below the rail follows the line of the flight, not each tread."""
    for a, c, d, e in ((-832, -828, -828, -826), (-704, -700, -706, -704)):
        line = [(-846, 0), (-534, 202), (-534, 238), (-846, 36)]
        m.detail.append(m.prism("yz", line, a, c, RUBBLE))
        # The return of the hand-height cap is clear of the stair's iron.
        m.detail.append(m.prism("yz", [(-846, 36), (-534, 238), (-534, 242),
                                       (-846, 40)], min(a, d), max(c, e), STONE))
        for y0, y1, z in ((-848, -846, 0), (-534, -512, 202)):
            m.trim((a, y0, z), (c, y1, z+36), RUBBLE)
            m.trim((min(a, d), y0, z+36), (max(c, e), y1, z+40), STONE)
    m.finish()


def gallery_stairs(m):
    """Separate public steps and former staff escape stair west of control."""
    t, b = m.trim, m.structural
    for sign in (-1, 1):
        # Upper landing bridges the gutter between the station ribs and the
        # two-storey return. The narrow rail reveals the stairs behind it.
        a, c = pair(sign, 558, 664)
        t((a, -496, 190), (c, -386, 202), sides(IRON, top="metal/metalfloor007a"))
        if sign > 0:
            t((664, -405, 190), (672, -386, 202), IRON)
        a, c = pair(sign, 600, 960)
        b((a, -512, 348), (c, -254, 366), sides(ZINC, bottom=CEILING))
        if sign < 0:
            landing_window(m)
        else:
            b((a, -270, 200), (c, -246, 348), PLASTER)
            b((a, -512, 200), (c, -496, 348), PLASTER)
        a, c = pair(sign, 600, 622)
        b((a, -386, 200), (c, -270, 348), PLASTER)
        b((a, -496, 310), (c, -386, 348), ASHLAR)
        m.finish()
    # Public stair, a 104 HU half-landing and a slightly shallower return flight.
    stairs(m, "x", 676, 832, -398, -276, 0, 104, 13,
           square_ends=True, flush_stringer=True, sheet="concrete/concretestair005a")
    b((832, -496, 0), (960, -270, 104), sides(PLASTER, top=TILES))
    stairs(m, "x", 832, 664, -490, -414, 104, 202, 14,
           square_ends=True, flush_stringer=True, sheet="concrete/concretestair005a")
    m.prop(casting("stair_loop"), (676, -389, 0), solid=6)
    b((673, -496, 0), (832, -411, 95), PLASTER)
    t((666, -496, 93), (832, -409, 98), STEEL)
    # Wrap the tiled half-landing into the return flight, keeping the
    # yellow civic notice on the unlined brick above the handrail.
    for z, height, depth, mat in ((104, 9, 6, STONE), (113, 29, 4, RUBBLE),
                                  (142, 5, 7, STONE)):
        t((960-depth, -496, z), (960, -270, z+height), mat)
        t((832, -496, z), (960-depth, -496+depth, z+height), mat)
        # Carry the same courses from the landing up to the gallery.
        # The six-unit plinth finishes flush with the outer stringer.
        h = z+98
        line = [(664, h), (832, z), (832, z+height), (664, h+height)]
        m.detail.append(m.prism("xz", line, -496, -496+depth, mat, 8))
        t((600, -496, h), (664, -496+depth, h+height), mat, 8)
        t((832, -270-depth, z), (960-depth, -270, z+height), mat)
        # The first flight extends to the plaster. Return its plinth
        # into the entry recess, level at the door and raked thereafter.
        h = z-104
        line = [(676, h), (832, z), (832, z+height), (676, h+height)]
        m.detail.append(m.prism("xz", line, -270-depth, -270, mat, 8))
        t((624, -270-depth, h), (676, -270, h+height), mat, 8)
        t((624, GALLERY_DOOR[1], h), (624+depth, -270-depth, h+height), mat, 8)
    m.prop("props_c17/light_domelight02_on", (800, -378, 330), solid=0)
    m.lamp((801, -370, 295), NEUTRAL, 202, 306)
    # Posted for passengers rounding the landing, clear of the stringer.
    m.entity("infodecal", (959, -342, 222), texture="decals/decalposter014d")
    m.lamp((691, -357, 142), WARM, 85, 239)
    # Back of the old loading desk. The two returns meet the brick and
    # the front of the landing without an open slot along the floor.
    t((-960, -496, 0), (-624, -270, 143), PLASTER)
    t((-960, -496, 143), (-664, -270, 202), sides(ZINC, top=TILES))
    t((-664, -386, 143), (-624, -270, 190), ZINC)
    t((-664, -386, 190), (-622, -270, 202), sides(ZINC, top=TILES))
    t((-664, -496, 143), (-624, -386, 190), PLASTER)
    # A door on the mezzanine leads to the evacuation stair. The lower
    # landing opens to the ticket hall behind the inspection booths.
    b((-960, -1152, 0), (-600, -964, 340), BRICK)
    b((-960, -964, 324), (-600, -512, 346), sides(ZINC, bottom=CEILING))
    b((-960, -512, 200), (-814, -496, 348), ASHLAR)
    b((-708, -512, 200), (-600, -496, 348), ASHLAR)
    b((-814, -512, 309), (-708, -496, 348), STONE)
    b((-960, -848, 0), (-832, -512, 324), PLASTER)
    b((-700, -848, 0), (-600, -512, 324), PLASTER)
    b((-600, -964, 202), (-576, -512, 326), ASHLAR)
    t((-832, -534, 183), (-700, -496, 202), sides(IRON, top=TILES))
    stairs(m, "y", -846, -534, -828, -704, 0, 202, 26,
           square_ends=True, sheet="concrete/concretestair001a")
    m.prop(casting("service_rail"), (-714, -846, 0), 90, solid=6)
    staff_string(m)
    # Refuge landing. A small directions plate is on axis from above,
    # out of sight from the platforms.
    # Carry the landing to the stone return. The old wall projected six
    # units past the stair brickwork and left half a course of the hall's
    # moulding in the middle of the plaster when seen from the queue.
    landing_finish(m)
    enamel(m, "hall", (-766, -957, 84), "north", 90, 22, thickness=4)
    portal(m, "station", "sorting", "east", narrow=True, label="parcels", distance=121)
    # Flank the service opening in heavier stone than the public doors.
    parcel_jamb(m)
    m.prop("props_c17/light_domelight02_on", (-771, -419, 330), solid=0)
    m.lamp((-773, -419, 301), PUBLIC, 86, 251)
    for y in (-604, -885):
        m.prop("props_c17/light_domelight02_on", (-764, y, 306), solid=0)
        m.lamp((-764, y, 265 if y == -604 else 176), WARM, 109 if y == -604 else 129, 289)
    m.finish()


def landing_finish(m):
    """The near portal casing starts at x=-574. Leave the nosing exposed."""
    m.trim((-832, -964, 0), (-574, -959, 37), RUBBLE)
    m.trim((-832, -964, 37), (-574, -957, 42), STONE)
    m.trim((-832, -964, 42), (-574, -961, 116), PLASTER)
    m.trim((-832, -964, 116), (-574, -958, 122), TIMBER)


def parcel_jamb(m):
    """The parcels passage is permanently open behind the checkpoint."""
    for y in (-836, -959):
        m.trim((-574, y-6, 0), (-548, y+6, 133), STONE, 8)
    m.trim((-574, -965, 133), (-548, -830, 146), ASHLAR, 8)
    m.prop(casting("booking_gate"), (-555, -897.5, 0), 90, solid=6)


def wayfinding(m):
    t = m.trim
    enamel(m, "west", (0, -368, 186.5), "north", 249, 43, thickness=3)
    for x in (330,):
        # The split-flap board is protected by a pressed steel top lip.
        t((x-113, -371, 205), (x+113, -349, 315), NAVY)
        t((x-116, -374, 314), (x+116, -339, 320), IRON)
        for u in (x-103, x+103):
            t((u-3, -376, 184), (u+3, -350, 205), IRON)
        enamel(m, "time", (x, -346, 260), "north", 214, 103, thickness=3)
        m.lamp((x, -286, 270), NEUTRAL, 85, 155)
    # The two centre faces are for boarding passengers. The outer plates
    # hang from the columns, leaving clearance for the signalman.
    for x, n in ((-473, 1), (-166, 2), (166, 3), (473, 4)):
        z = 181
        for u in (-14, 14):
            t((x+u-1, 253, z+23), (x+u+1, 255, 351), IRON)
        enamel(m, "platform"+str(n), (x, 256, z), "north", 49, 49, back=True, thickness=4)
    old_claims(m)
    enamel(m, "gallery", (581, sum(GALLERY_DOOR)/2, 150), "west", 119, 31, thickness=19)
    enamel(m, "baggage", (-581, 128, 150), "east", 152, 36, thickness=20)
    enamel(m, "staff", (-759, -492, 325), "north", 108, 22, thickness=4)
    # The smaller works plate is hung at the foot of the departure aisle.
    for x in (425, 521):
        t((x-1, 253, 150), (x+1, 255, 351), IRON)
    enamel(m, "to_works", (473, 252, 138), "south", 112, 27, back=True, thickness=4)
    from hall import platform_guide
    platform_guide(m, FRONT)
    m.finish()


def passenger_rail(m, x, start, end, floor, centres):
    """Stock lobby castings support a continuous wooden handrail.

    Each module spans 64.2 HU. Its foot lies at -18.94 and the centre of
    the arched sockets is at +17. Keep a plain collision hull so none of
    the luggage or the player's feet can catch on individual uprights.
    """
    for y in centres:
        m.prop(POST+"handrail_64decoration001a", (x, y, floor+18.94), solid=0)
    m.trim((x-1.5, start, floor), (x+1.5, end, floor+37), "tools/toolsclip")
    m.trim((x-2, start, floor+37), (x+2, end, floor+40), TIMBER, 8)


def checkpoint(m):
    # The security barrier cuts across all three historic archways. It
    # passes behind the stair entrance, leaving the upper gallery usable.
    # The first and third stone arches remain open to sight and sound.
    t = m.trim
    steel = "metal/metalcombine002"
    cheek = "metal/metalcombine001"
    wire = Surface("metal/metalfence007a", .21, .21)
    gate = "props_combine/"
    def panel(a, c):
        # The door must read as openwork from either side.
        t((a, -459, 0), (c, -443, 19), steel)
        t((a, -457, 19), (c, -445, 25), cheek)
        t((a, -455, 25), (c, -452, 126), sides(north=wire, south=wire))
        t((a, -461, 126), (c, -443, 133), steel)
        for u in (a, c):
            t((u-5, -463, 0), (u+5, -440, 151), steel)
            t((u-9, -467, 0), (u+9, -436, 31), cheek)
        t((a, -454, 93), (c, -448, 96), STEEL)
    for a, c in ((-560, -425), (-265, -158), (179, 356), (379, 556)):
        panel(a, c)
    t((355, -465, 0), (380, -441, 137), steel)
    t((-596, -463, 0), (-568, -442, 146), steel)
    t((562, -463, 0), (596, -442, 146), steel)
    for x in (-421, -268, 185, 375):
        m.prop(gate+"combine_barricade_bracket01a", (x, -441, 89), 90, solid=0)
    m.finish()
    # Staff passage serving parcels. The south-side jamb holds a sealed
    # gate on captive rollers. Slide horizontally behind the screen.
    for x in (-414, -276):
        t((x-7, -472, 0), (x+7, -443, 142), STEEL)
    t((-424, -473, 119), (-265, -433, 143), steel)
    enamel(m, "parcels", (-345, -431, 131), "north", 80, 18)
    m.entity("func_door", (-345, -466, 59),
             children=[m.brush((-407, -471, 0), (-283, -461, 119), "tools/toolsinvisible")],
             targetname="ws_parcel_gate", movedir="0 180 0", lip=-4,
             speed=107, wait=-1, dmg=0, spawnflags=0, noise1="Doors.Move6", noise2="Doors.FullOpen6")
    m.prop("props_c17/gate_door02a", (-345, -468, 64), 90, solid=0, kind="dynamic_override",
           name="ws_parcel_leaf", DisableBoneFollowers=1)
    m.entity("logic_auto", (-315, -418, 77),
             events=[out("OnNewGame", "ws_parcel_leaf", "SetParent", "ws_parcel_gate", .1, 1)])
    m.finish()
    # Permanent service booth and reader. A second mechanism controls the
    # central wicket, with a clear passage of 98 HU when it is retracted.
    m.prop(gate+"combine_booth_short01a", (123, -350, 1), -90)
    t((54, -459, 0), (176, -427, 128), steel)
    t((-158, -469, 0), (-59, -460, 129), steel)
    # Seat the reader against a tapered enclosure outside the 98 HU lane.
    m.prop(casting("validator"), (-106, -423, 0))
    # Punched halves around the reader. The main break in the queue
    # remains clear from the wicket to the platform edge.
    m.entity("infodecal", (-111, -369, 1), texture="overlays/rationpapers01")
    for u in (-54, 54):
        t((u-5, -475, 0), (u+5, -414, 139), cheek)
    t((-174, -477, 129), (181, -413, 152), steel)
    t((-88, -444, 152), (91, -399, 167), cheek)
    # A small stock enamel on the face of the steel lintel. The reader
    # and the booth lamp already identify this gate from the platform.
    from rail_office import control
    control(m, -412, 139, "security")
    # An administrative order is hung from the gallery, facing arrivals.
    # The split-flap board on the other side is still a railway fixture.
    m.prop(casting("requisition"), (-253, -356, 147), solid=0)
    t((-173, -391, 144), (-157, -371, 178), IRON)
    t((-174, -393, 171), (-156, -382, 186), STEEL)
    m.prop("props_wasteland/speakercluster01a", (-165, -357, 158), 90, solid=0)
    m.lamp((-258, -261, 266), NEUTRAL, 89, 184)
    solids = [m.brush((-50, -452, 1), (50, -443, 24), cheek),
              m.brush((-50, -452, 102), (50, -443, 125), cheek),
              m.brush((-50, -448, 24), (50, -446, 102), sides(north=wire, south=wire))]
    for u in (-46, 0, 46):
        solids.append(m.brush((u-4, -454, 22), (u+4, -442, 104), steel))
    m.entity("func_door", (0, -447, 63), children=solids, targetname="ws_control_gate",
             movedir="0 0 0", lip=-7, speed=127, wait=-1, dmg=0, spawnflags=0,
             events=[out("OnOpen", "ws_reader", "Skin", "0"),
                     out("OnClose", "ws_reader", "Skin", "1")],
             noise1="Doors.Move7", noise2="Doors.FullClose7")
    # The complete console includes a floor stand. Wake the screen
    # only on a real release, including releases on a return to the station.
    m.prop(gate+"combine_interface001", (-106, -355, 0), 90, kind="dynamic_override",
           name="ws_reader", skin=1, DisableBoneFollowers=1)
    m.prop(gate+"combine_light001a", (122, -373, 127), 90, solid=0)
    m.lamp((125, -293, 98), (169, 212, 246), 71, 205)
    m.lamp((164, -340, 105), PUBLIC, 15, 105)
    m.lamp((-88, -310, 91), PUBLIC, 104, 198)
    # Light the inspection face below the name of the old station.
    # The two batten fittings sit on the angled metal cheeks.
    for x in (-54, 54):
        m.prop(gate+"combine_light002a", (x, -407, 75), 90, solid=0)
    m.lamp((0, -344, 83), (143, 211, 225), 144, 222)
    m.prop("props_c17/light_domelight02_on", (0, -488, 181), solid=0)
    m.lamp((0, -495, 123), WARM, 145, 243)
    m.lamp((-345, -390, 106), PUBLIC, 102, 189)
    m.prop("props_c17/light_domelight02_on", (-345, -402, 181), 0, solid=0)
    m.finish()

    # Both lines end short of the inspection windows. Leave room to turn
    # from the officer across to either gate, including room to pass an NPC.
    for x in (-63, 63):
        passenger_rail(m, x, -226, -151, 1, (-189,))
    m.finish()



def platform_safety(m):
    # The mail track has no end platform. A low service stair beside the
    # buffers lets a passenger who jumps the rail get back up unaided.
    rail(m, "x", 220, 372, -10, 1, posts=3, wood=False)
    for x in (218, 375):
        rail(m, "y", -9, 137, x, 2, posts=3, wood=False)
    m.trim((235, 67, -64), (358, 106, -54), STEEL)
    stairs(m, "y", 106, 190, 239, 354, -54, 2, 7, decking="metal/metalfloor007a")
    m.trim((222, 190, -9), (370, 217, 2), STEEL)
    m.finish()
    # Keep the service path below the tracks for scenery and maintenance.
    # The buffers, rolling stock and platform already stop the player.
    for s in (-1, 1):
        a, c = pair(s, 224, 368)
        top = 91 if s > 0 else -19
        m.trim((a, 218, -80), (c, 1968, top), CLIP)
        m.trim((a, 218, -80), (c, 1968, top+2), NPC_CLIP)
    m.finish()


def paths(m):
    # Walkable lines on each platform, with a node on either side of
    # every moving barrier. The loft and the service stair are continuous.
    for y in (-36, -192, -322):
        xs = [-490, -342, -168, 0, 283, 494]
        if y == -192:
            xs += [152]
        for x in xs:
            m.node(x, y, 8)
    # Havas makes his report on the open side of the booth. Keep
    # both stops off the queue and clear of the clerk's sight line.
    for x, y in ((204, -286), (117, -296), (381, -191), (444, 154), (-472, 57)):
        m.node(x, y, 8)
    m.node(-302, 57, 8)
    m.node(-412, 45, 8)
    for x in (-478, -119, 119, 481):
        for y in (127, 323, 578, 831, 1070, 1306, 1471):
            m.node(x, y, 6)
    for x, y in ((0, 395), (-79, 490), (0, 567), (0, 938), (0, 1188)):
        m.node(x, y, 6)
    for x in (-345, 0, 342):
        m.node(x, -554, 6)
    for y in (-644, -798, -915, -1062):
        for x in (-352, -80, 129, 354):
            m.node(x, y, 6)
    # The little queue stands to the side of the customer at Window Two.
    # Route around both column bases to the right-hand telephone.
    for x, y in ((478, -923), (483, -1054), (252, -1040), (-245, -1045), (-466, -1058)):
        m.node(x, y, 6)
    m.node(-498, -909, 6)
    m.node(-662, -904, 6)
    m.node(-781, -896, 6)
    for y, h in ((-817, 26), (-741, 77), (-654, 130), (-578, 179)):
        m.node(-773, y, h+9)
    for x in range(-759, 644, 169):
        m.node(x, -454, 208)
    m.node(646, -454, 208)
    m.node(756, -454, 159)
    m.node(878, -454, 110)
    m.node(878, -344, 110)
    m.node(756, -344, 69)
    m.node(641, -344, 6)


def rolling_stock(m):
    # End-loading commuter stock. The local datum of the car is at rail
    # height minus 8. The finished floor is +72 relative to that datum.
    # The bogies are below platform level. The opening is offset 1 HU
    # from the centre of the model and is exactly 56 by 112.
    x = -295
    inv = "tools/toolsinvisible"
    t = m.trim
    for i, y in enumerate((492, 1156, 1820)):
        m.prop(POST+"passengercar001", (x-1, y, -72), 0, kind="dynamic_override",
               solid=0, disableshadows=1, DisableBoneFollowers=1)
        # Use simple, contiguous collision across the sill and gangway.
        # No collision with the thin window trims or hanging handles.
        t((x-64, y-320, -18), (x+64, y+320, 0), inv)
        for sign in (-1, 1):
            p = x+sign*61
            t((p-3, y-320, 0), (p+3, y+320, 129), inv)
            if i == 0:
                a, c = pair(sign, 28, 58)
                t((x+a, y-320, 0), (x+c, y-314, 122), inv)
            else:
                t((x-58, y+sign*314-2, 0), (x+58, y+sign*314+2, 122), inv)
            yaw = 180 if sign > 0 else 0
            for offset in (-190, -63, 63, 190):
                if i == 0:
                    m.prop(POST+"traincar_seats001", (x+sign*43, y+offset, 0), yaw)
                    m.prop(POST+"traincar_rack001", (x+sign*47, y+offset, 92), yaw,
                           solid=0, disableshadows=1)
                elif i == 1 and sign < 0:
                    m.prop(POST+"traincar_seats001", (x+sign*43, y+offset, 0), yaw,
                           solid=0, fademindist=800, fademaxdist=1152)
        if i == 0:
            t((x-58, y+314, 0), (x+58, y+320, 122), inv)
            # The rolling stock's inner skin is at +134, above the end
            # door lintel. Anchor the lamps and rails to the skin.
            t((x-58, y-314, 134), (x+58, y+314, 136), inv)
            for s in (-1, 1):
                m.prop(casting("coach_rail"), (x+s*24, y, 0), 180 if s > 0 else 0, solid=6)
                # The seat faces are 29 HU off centre, but the posts stand
                # proud at 23.9. Blend only this lip for the walking hull.
                # Keep both the space between seats and their physics hulls.
                for offset in (-190, -63, 63, 190):
                    edge = [(x+s*u, y+offset+v) for u, v in (
                        (30, -36), (23, -4), (23, 4), (30, 36))]
                    m.detail.append(m.prism("xy", edge, 0, 75, CLIP))
                # Lead the passenger from the last seat into the 56 HU door
                # from either side. The moving leaf keeps its own obstruction.
                lead = [(x+s*u, v) for u, v in (
                    (35, 142), (30, 142), (27, 165), (27, 181), (30, 224), (35, 224))]
                m.detail.append(m.prism("xy", lead, 0, 92, CLIP))
            for u in (-168, 123):
                m.prop(casting("coach_socket"), (x, y+u, 110), solid=0)
                m.prop("props_c17/light_domelight02_on", (x, y+u, 110), 0, solid=0)
                m.lamp((x, y+u, 86), (176, 222, 199), 47, 158)
            m.prop("props_c17/suitcase001a", (x-43, y+184, 104), 96, kind="dynamic_override", solid=0)
            m.prop("props_c17/suitcase001a", (x+42, y-83, 104), 90, kind="dynamic_override", solid=0)
        if i != 2:
            m.prop(POST+"passengercardoor001", (x, y+318, 56), 0, solid=0,
                   kind="dynamic_override", DisableBoneFollowers=1)
            for s in (-1, 1):
                p = x+32*s
                t((p-3, y+319, -5), (p+3, y+345, 112), NAVY)
            t((x-35, y+319, 112), (x+35, y+345, 118), NAVY)
            t((x-35, y+319, -12), (x+35, y+345, -1), IRON)
        m.finish()

    # High-level end platform above the buffer stop. It extends into the
    # crowd lane but stops short of the two trackside inspection paths.
    for p in (x-55, x-3, x+52):
        t((p-4, 61, -26), (p+4, 171, -5), STEEL)
    # Both plates end at the trench walls. There is no patch of steel
    # under the raised curb or coincident with the passenger paving.
    t((-368, 56, -7), (-224, 172, 0), "metal/metalfloor007a")
    t((-368, -16, -8), (-224, 56, 0), STEEL)
    # The west exit under the baggage sign needs a full 99 HU return.
    passenger_rail(m, x-68, 99, 168, 0, (133,))
    passenger_rail(m, x+68, 2, 168, 0, (46, 124))
    m.finish()

    # The transit authority has locked the remaining coaches. This door
    # slides into the jamb once. Repeat visits preserve the open state.
    m.entity("func_movelinear", (x, 169, 56), children=[m.brush((x-28, 167, 0), (x+28, 171, 112), inv)],
             targetname="coach_slide", movedir="0 180 0", startposition=0, movedistance=59,
             speed=69, blockdamage=0)
    m.prop(POST+"passengercardoor001", (x, 169, 56), 180, kind="dynamic_override",
           name="coach_leaf", DisableBoneFollowers=1, solid=0)
    m.entity("logic_auto", (x, 371, 69),
             events=[out("OnNewGame", "coach_leaf", "SetParent", "coach_slide", .25, 1)])
    m.entity("ambient_generic", (x, 188, 90), targetname="coach_latch", health=7, radius=550,
             message="ambient/levels/citadel/stalk_traindooropen.wav", spawnflags=48)
    m.entity("trigger_once", children=[m.brush((x-61, 186, 0), (x+61, 303, 92), TRIGGER)],
             spawnflags=1, events=[out("OnStartTouch", "coach_latch", "PlaySound"),
                                   out("OnStartTouch", "coach_slide", "Open", delay=.27)])
    m.entity("info_player_start", (x, 455, 5), angles="0 -90 0")
    relief_train(m, "station")
    for x in (-167, 167):
        m.prop(POST+"light_signal001a", (x, 1610, 96), 180)
    waiting_island(m)


def waiting_island(m):
    """The public side faces the arriving train, dispatch faces the mail.

    Keep both long lanes and the sightline from the leading door to
    Control. Leave a transverse path on either side of the weigh point.
    Only the staff end of the platform is still used for sorting.
    """
    # Clock and reset plinth. Backrests point inward. No narrow false
    # path between seats for players to get stuck in or NPCs to route to.
    m.prop(POST+"clock01", (0, 231, 67.56), -90)
    for y in (292, 752):
        for s in (-1, 1):
            m.prop(POST+"bench_indoor001a", (s*17, y, 18.5), 0 if s > 0 else 180)
    # The city's requisitioned posting column carries the same sheets
    # that are displayed at the tram stop. Worn side to the incoming lane.
    m.prop(casting("bill_column"), (0, 650, 0), -29)
    m.prop(POST+"trashcan_indoor001b", (0, 821, 20), 96)
    m.entity("infodecal", (-21, 846, 1), texture="overlays/rationpapers01")

    # Pivot faces west. The inclined sheet sits behind the leading
    # edge of the weighing bed. Only the sheet responds to Use.
    m.prop(casting("parcel_scale"), (-14, 490, 0), -90)
    m.entity("func_button", (-14, 490, 42), targetname="kin_scales", spawnflags=1025,
             responsecontext="rpm_document:Weigh ticket", wait=.8, sounds=0, children=[
                 m.brush((-20, 481, 34), (-9, 499, 51), "tools/toolsinvisible")])
    m.entity("infodecal", (-54, 484, 1), texture="decals/decalstain006a")
    # Leave clearance under the station pendant. No bench or cart sits
    # in the loading gap at the joint between coaches one and two.
    m.prop(POST+"benchoutdoor01a", (17, 1090, 11.4), 0)
    # The railway cart has prop_data and a separate convex chassis.
    m.prop("props_junk/pushcart01a", (-31, 1084, 34), 86, kind="dynamic_override",
           solid=6, fademindist=1344, fademaxdist=1568)
    m.finish()


def viaduct(m):
    """Two working bores in the same rail corridor as the tram approach."""
    b, t = m.structural, m.trim
    b((-960, 2240, -80), (960, 2272, 332), BLACK, 32)
    for a, c in ((-960, -378), (-214, 214), (378, 960)):
        b((a, 1976, 0), (c, 2240, 215), RUBBLE, 32)
    for x in (-296, 296):
        # Follow the riveted half-ellipse on West's standard iron bridge.
        # The tightest corner of the coach roof clears the web by 34 HU.
        rim = [(x+round(82*math.cos(i*math.pi/12)), 130+round(48*math.sin(i*math.pi/12)))
               for i in range(13)]
        for a, c in zip(rim, rim[1:]):
            m.detail.append(m.prism("xz", [a, c, (c[0], 196), (a[0], 196)],
                                    1976, 2240, BRICK, 16))
        b((x-82, 1976, 196), (x+82, 2240, 215), BASE, 32)
        m.prop(casting("viaduct_bow"), (x, 1976, 0), solid=0)
        for s in (-1, 1):
            a, c = pair(s, 82, 105)
            t((x+a, 1964, 0), (x+c, 1976, 131), CLIP)
        # Mount the working light on the inside return, away from the
        # travel envelope and under the parapet, clear of the top bolts.
        m.prop("props_silo/floodlight", (x, 1954, 214), -90, solid=0)
        m.lamp((x, 1923, 184), (229, 201, 154), 84, 235)
        m.finish()
    # Louvered intakes at the back of the platforms feed the service
    # rooms under the street. The masonry courses stop at the iron posts.
    for left, right, intake in ((-622, -401, -498), (-191, 191, 0), (401, 622, 498)):
        t((left, 1966, 0), (right, 1976, 14), ASHLAR)
        t((left, 1970, 14), (right, 1976, 184), BRICK)
        m.prop(casting("bridge_vent"), (intake, 1970, 0), solid=0)
        t((intake-29, 1958, 14), (intake+29, 1970, 174), CLIP)
    t((-622, 1954, 207), (622, 1976, 215), STONE)
    t((-622, 1952, 215), (622, 1976, 228), ASHLAR)
    m.prop("props_wasteland/bridge_railing", (-10, 1963, 228), solid=0)
    for s in (-1, 1):
        a, c = pair(s, 612, 652)
        t((a, 1948, 252), (c, 1976, 281), RUBBLE)
        t((a-2, 1946, 281), (c+2, 1978, 286), STONE)
    # Cable_1152 has attachment pairs at z=-61 and +60. These are 121
    # units apart, like the cleats on both faces of pole_448connection002b.
    # A short strap across the two ears bears each eye of the cable.
    for s in (-1, 1):
        x = 579*s
        t((x-19, 1714, 0), (x+19, 1774, 28), RUBBLE)
        t((x-21, 1712, 28), (x+21, 1776, 32), STONE)
        m.prop(POST+"pole_448connection002b", (x, 1744, 256))
        for z in (273, 394):
            a, c = pair(s, 574, 585)
            t((a, 1724, z-6), (c, 1764, z+6), IRON)
    m.prop(POST+"cable_1152connection001b", (0, 1744, 334), solid=0)
    m.finish()


def clock_end(m):
    # The masonry clock was left in place when the inspection gallery
    # was inserted. The old ironwork rises from two separate springers.
    t = m.trim
    x, y, z = 0, -476, 433
    for side in (-1, 1):
        m.girder("xz", (side*296, 325), (side*51, z+6), y-17, y-9, 9, IRON)
        m.girder("xz", (side*153, 520), (side*33, z+40), y-17, y-9, 6, STEEL)
        m.girder("xz", (side*160, 310), (side*36, z-36), y-17, y-9, 6, STEEL)
    t((-5, y-19, 302), (5, y-7, 586), IRON)
    ring = [(round(72*math.cos(i*math.pi/12)), z+round(72*math.sin(i*math.pi/12)))
            for i in range(24)]
    m.detail.append(m.prism("xz", ring, y-24, y-4, IRON))
    from station_clock import clock
    clock(m, "ws_terminus", (x, y+1, z), 90, scale=2)
    m.lamp((0, -421, z+5), (221, 210, 179), 29, 142)
    # An enamel fascia below separates the mezzanine from the control.
    t((-132, -383, 161), (132, -371, 211), NAVY)
    t((-137, -384, 158), (137, -368, 164), IRON)
    t((-137, -384, 209), (137, -368, 214), IRON)
    m.finish()


def public_address(m):
    # One signal for the first passenger on the end platform. The other
    # speaker is inside control and only plays after a report is filed.
    for name, track, at, radius in (
        ("ws_pa", "arrival", (-165, -344, 158), 1114),
        ("ws_pa_work", "work", (-501, 174, 140), 594),
        ("ws_discrepancy", "hold", (97, -377, 79), 440),
        ("ws_kin_pa", "claimant", (-165, -344, 158), 1114),
    ):
        m.entity("ambient_generic", at, targetname=name, health=8, radius=radius,
                 message="city27/west/"+track+".wav", spawnflags=48)
    m.entity("trigger_once", children=[m.brush((-333, 143, 1), (-258, 168, 105), TRIGGER)],
             spawnflags=1, events=[out("OnStartTouch", "ws_pa", "PlaySound", delay=.12)])
    # The side platform announcement plays after returning from the luggage
    # room only if the player has accepted a job. It is fired by the story.


def station_lighting(m):
    # The pendants are hung from the ridge beam. One former platform has
    # been taken out of service, only the arrival side is fully powered.
    for y in (24, 598, 1178):
        m.prop(POST+"light_256ceilingmounted001a", (0, y, 373), solid=0,
               kind="dynamic_override", modelscale=.72, DisableBoneFollowers=1)
        m.lamp((0, y, 211), (233, 219, 193), 148, 373)
    for side in (-1, 1):
        for y in (-256, 256, 768, 1280):
            # Use the version without a second public-address horn.
            # The feed descends 22 HU behind the origin to the steel
            # face at 557. The controller sits in the stone collar.
            powered = side < 0 or y < 512
            m.prop(POST+"column_light001b", (side*535, y, 137),
                   90 if side == 1 else -90, solid=0, skin=int(powered))
            if powered:
                m.lamp((side*497, y, 163), (241, 220, 186), 110, 309)
    m.entity("env_soundscape", (3, -235, 88), radius=2860,
             soundscape="d1_trainstation.Platform")
    m.entity("env_soundscape", (0, -803, 76), radius=466, soundscape="d1_trainstation.Turnstyle")
    m.entity("env_cubemap", (-295, 326, 61), cubemapsize=0)


def environment(m):
    m.entity("light_environment", (95, -180, 300), angles="0 142 0", pitch=-47,
             _light="255 226 181 552", _ambient="170 196 231 137", _lightHDR="-1 -1 -1 1",
             _ambientHDR="-1 -1 -1 1", _lightscaleHDR=1, _AmbientScaleHDR=1, SunSpreadAngle=3)
    m.entity("env_fog_controller", (82, -160, 212), fogenable=1, fogstart=540, fogend=4860,
             fogmaxdensity=.68, fogcolor="153 174 186", fogcolor2="202 207 205",
             use_angles=1, angles="0 142 0", farz=7200, spawnflags=1)
    m.entity("env_tonemap_controller", (54, -164, 212), targetname="city_tone")

    for y in (-256, 424, 1136):
        m.entity("env_cubemap", (0, y, 67), cubemapsize=0)
    m.entity("env_cubemap", (72, -812, 67), cubemapsize=0)
    m.entity("env_cubemap", (-360, -879, 66), cubemapsize=0)


def western_station(*, include_skyline=True):
    m = District("sky_day01_04")
    outside(m)
    ground(m)
    iron_and_glass(m)
    side_arcades(m)
    impounded_cart(m)
    concourse(m)
    ticket_hall(m)
    rolling_stock(m)
    platform_safety(m)
    paths(m)
    environment(m)
    clock_end(m)
    station_lighting(m)
    public_address(m)
    gallery_stairs(m)
    checkpoint(m)
    wayfinding(m)
    if include_skyline:
        skyline(m)
    return m
