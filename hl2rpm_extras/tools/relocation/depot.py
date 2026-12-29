"""The last short working. A stranded motor car linking the two platforms."""
from __future__ import annotations

from architecture import Surface, fit, fitted_panel, sides
from civic import INVISIBLE
from facades import BT, COPPER, TIN, Elevation
from railway import ASHLAR, BASE, BRICK, IRON, LIME, RUBBLE, STEEL, STONE, ZINC
import tram412


RED = "brick/brickwall053a"
SOOT = "brick/brickwall044a"


def motor_car(m):
    x, y, z = tram412.ORIGIN
    m.entity("info_lighting", (x, y-80, z+82), targetname="sq_car_light")
    m.prop(tram412.MODEL+".mdl", (x, y, z), lightingorigin="sq_car_light")

    def glass(sign, a, b, lo=81, hi=129):
        x0, y0 = (x+sign*a[0], y+sign*a[1])
        x1, y1 = (x+sign*b[0], y+sign*b[1])
        # Carriage glass has a shaded seal around its perimeter. Register
        # the seal to each sash, avoiding the wired station glazing.
        margin = 10 if a[0] == 263 else (5 if lo == 78 else 7)
        span = 128-2*margin
        clear = Surface("glass/glasswindow017a", sx=margin, sy=margin,
                        fit=(span, span), period=(128, 128))
        faces = sides(east=clear, west=clear) if a[0] == 263 else sides(north=clear, south=clear)
        pane = m.brush((min(x0, x1), min(y0, y1), z+lo),
                       (max(x0, x1), max(y0, y1), z+hi), faces)
        m.entity("func_breakable", ((x0+x1)/2, (y0+y1)/2, z+(lo+hi)/2), children=[pane],
                 material=0, health=7, spawnflags=0, ExplodeDamage=0, ExplodeRadius=0,
                 rendermode=0, renderamt=255, PerformanceMode=1)

    for end in (-1, 1):
        # The two lost panes on the downwind side have been left out.
        for i, (start, stop) in enumerate(zip(tram412.WINDOWS, tram412.WINDOWS[1:])):
            if end == 1 and i in (0, 3):
                continue
            glass(end, (start+2, -53), (stop-2, -52), 83)
        for a, b in ((-228, -194), (193, 228)):
            glass(end, (a, -53), (b, -52))
        for a in (-186, -148):
            glass(end, (a, -53), (a+27, -52), 78, 126)
        glass(end, (263, -29), (264, 29))
    # The driver's removable hand wheel is on the east controller only.
    # Use a non-solid spindle and keep the hand target over the console,
    # well clear of the vestibule and of the driver's folding seat.
    bx, by, bz = x+248, y-3, z+78
    shaft = m.brush((bx-2, by-2, bz-3), (bx+2, by+2, bz+2), IRON)
    m.entity("func_door_rotating", (bx, by, bz), targetname="tr_spindle",
             children=[shaft], speed=54, wait=-1, distance=23, dmg=0,
             spawnflags=8+16+32+512+4096)
    m.prop("props_pipes/valvewheel002a", (bx, by, bz), kind="dynamic_override",
           parentname="tr_spindle", solid=0, name="tr_handwheel")
    m.entity("func_button", (bx, by, bz+7), targetname="tr_rim",
             spawnflags=1025, wait=.66, sounds=0,
             children=[m.brush((bx-10, by-10, bz+2), (bx+10, by+10, bz+12), INVISIBLE)])
    m.entity("ambient_generic", (bx-15, by, bz+4), targetname="tr_pawl",
             message="buttons/lever7.wav", health=7, radius=240, pitch=89,
             pitchstart=89, spawnflags=16 | 32)
    # Only the small lamps over the two step wells still work.
    for end in (-1, 1):
        m.lamp((x+end*163, y, z+128), (236, 185, 107), 25, 151)
    landing = sum(tram412.DOOR)//2
    for s in (-1, 1):
        for offset, ground in ((0, 44), (-108, 0)):
            m.node(x+s*landing, y+s*offset, z+ground+6)
    m.node(x, y, z+49)


def fanlight(e):
    """Raking parapet over a shallow arch spanning the pair of doors."""
    b, m = e.band, e.m
    x, y, z = e.xyz

    def panel(outline, back, face, material):
        pts = [(y+u, z+h) for u, h in outline]
        m.detail.append(m.prism("yz", pts, x+back, x+face, material, 16, IRON))

    def strap(a, c, back, face, thickness, finish):
        m.girder("yz", (y+a[0], z+a[1]), (y+c[0], z+c[1]), x+back, x+face, thickness, finish)

    # Rear slope is hidden by the head wall from below but seen from
    # Terez. The edge of the monitor sits behind the outer stone coping.
    b(-179, 179, -141, -14, 284, 309, BRICK, 32)
    panel([(-179, 309), (179, 309), (0, 391)], -141, -15, TIN)
    panel([(-181, 261), (181, 261), (181, 309), (0, 399), (-181, 309)], -15, 0, SOOT)
    arc = [(-155, 280), (-135, 305), (-104, 326), (-56, 341), (0, 347),
           (56, 341), (104, 326), (135, 305), (155, 280)]
    panel(arc, 0, 3, fit("metal/metalwall012b", repeats=4))
    for i, (p, q) in enumerate(zip(arc, arc[1:])):
        strap(p, q, 3, 11, 8, STONE)
        if i:
            strap((0, 279), p, 3, 8, 3, IRON)
    for sign in (-1, 1):
        strap((0, 394), (sign*191, 299), 0, 13, 9, ASHLAR)
        strap((0, 402), (sign*193, 306), -26, 19, 6, STEEL)
        strap((0, 389), (sign*184, 305), -145, -22, 6, TIN)
    b(-12, 12, 4, 15, 344, 365, STONE)
    b(-16, 16, 0, 16, 361, 367, LIME)
    b(-20, 20, -18, 18, 387, 411, BRICK)
    b(-24, 24, -21, 22, 411, 420, ASHLAR)
    b(-188, 188, -4, 8, 261, 274, ASHLAR)
    b(-191, 191, 0, 15, 273, 281, STONE)
    b(-192, 192, 0, 18, 277, 280, TIN)
    m.finish()


def shutters(e, side):
    """Paired in-swinging gates. A closed motor fits below the feed wire."""
    c = side*83
    m, b = e.m, e.band
    x, y, z = e.xyz
    # Calm green paint survives on the north track. The used entrance
    # lost both of its upper lights and has galvanised patches below.
    plate = fitted_panel("metal/metaldoor001a" if side == 1 else "metal/metaldoor005a")
    b(c-75, c+75, -21, -13, 2, 149, e.front(plate, IRON))
    for hand in (-1, 1):
        mid = c+hand*37
        b(mid-36, mid+36, -21, -13, 149, 221, e.front(fit("metal/metalwall012b"), STEEL))
        if side < 0:
            b(mid-33, mid+33, -13, -10, 151, 218, Surface("metal/metalwall001c", .16, .24))
            m.girder("yz", (y+mid-31, z+155), (y+mid+31, z+214), x-10, x-7, 6, STEEL)
        else:
            b(mid-2, mid+2, -13, -9, 149, 218, IRON)
        for h in (18, 131, 204):
            start, stop = sorted((mid+hand*6, mid+hand*39))
            b(start, stop, -12, -7, h, h+4, IRON)
            j = mid+hand*34
            b(j-2, j+2, -8, -4, h-4, h+9, STEEL)
        # Fixed staple and shackle sit within reach from the street.
        j = c+hand*7
        b(j-1, j+1, -13, -6, 45, 57, STEEL)
    for u in (c-72, c, c+72):
        b(u-3, u+3, -13, -8, 1, 224, IRON)
    for h in (3, 146, 220):
        b(c-73, c+73, -13, -7, h, h+5, IRON)
    b(c-12, c+12, -6, -3, 48, 53, STEEL)
    b(c-3, c+2, -4, 0, 42, 50, IRON)
    b(c-76, c+76, -24, -6, 224, 243, ZINC)
    b(c-77, c+77, -27, 3, 243, 251, IRON)
    # Porcelain feed-through at each head, aligned with the collector.
    for top in (234, 239, 244):
        b(c-4, c+4, 2, 12, top-2, top+1, STONE)
    b(c-2, c+2, 5, 9, 228, 253, STEEL)
    m.finish()


def feeder(e):
    """A later switch room closes the gap to the boarding house."""
    b, m = e.band, e.m
    x, y, z = e.xyz
    # Brick skin set back behind the stone quoins and a slate hip.
    b(-448, -182, -149, 37, 1, 245, RED, 32, world=True)
    b(-444, -185, 37, 42, 1, 33, RUBBLE)
    b(-444, -185, 37, 45, 32, 37, STONE)
    for axis in (-429, -276, -197):
        b(axis-9, axis+9, 37, 48, 6, 238, BRICK)
        b(axis-12, axis+12, 35, 50, 6, 31, ASHLAR)
        b(axis-11, axis+11, 36, 51, 221, 237, STONE)
    b(-446, -178, 32, 51, 137, 146, ASHLAR)
    for low, height in ((41, 89), (151, 77)):
        for axis in ((-389, -320) if low < 100 else (-389, -320, -237)):
            b(axis-29, axis+29, 36, 41, low, low+height, e.front(fit("brick/brickwall031b")))
            b(axis-31, axis+31, 37, 52, low-3, low+2, ASHLAR)
    b(-456, -172, -155, 53, 234, 247, ASHLAR)
    b(-459, -171, -158, 57, 247, 252, STEEL)
    e.pitch(-458, -171, -157, 56, 252, 62, 90, COPPER)
    e.stack(-355, -67, 305, 43, 45, 106)
    # A steel service door below the feeder room. The threshold sits
    # above the cobbles but is low enough to approach in a single step.
    b(-269, -205, 37, 51, 6, 111, IRON)
    b(-264, -210, 51, 54, 8, 107, e.front(fitted_panel("metal/metaldoor028b")))
    b(-267, -207, 45, 65, 6, 10, BASE)
    b(-270, -204, 44, 79, 110, 115, TIN)
    for u in (-264, -210):
        m.girder("xz", (x+49, z+93), (x+75, z+111), y+u-1, y+u+1, 3, STEEL)
    e.sign("feeder", -237, 44, 126, 68, 17)
    m.prop("props_c17/light_cagelight01_on", e.p(-237, 55, 109), solid=0)
    m.lamp(e.p(-237, 76, 97), (253, 153, 91), 40, 166)
    Elevation(m, e.p(0, 37, 0), "east").pipes(-415, 246)
    m.finish()


def shed(m, lane):
    """The western terminus is a two-road car barn with a live feeder room."""
    e = Elevation(m, (-2096, -1136, lane), "east")
    b = e.band
    b(-512, 512, -142, -87, -3, 167, BRICK, 32, world=True)
    b(-184, 184, -143, -21, -2, 289, RED, 32, world=True)
    for side in (-1, 1):
        shutters(e, side)
    for u in (-169, 0, 169):
        d = 12 if u else 8
        high = 321 if u else 260
        b(u-d, u+d, -21, 8, 0, high, RED)
        b(u-d-3, u+d+3, -13, 15, 0, 36, RUBBLE)
        b(u-d-2, u+d+2, -14, 16, 36, 44, STONE)
        b(u-d-3, u+d+3, -19, 13, 219, 228, ASHLAR)
        if u:
            b(u-14, u+14, -21, 15, high-3, high+7, STONE)
            b(u-15, u+15, -23, 16, high+7, high+10, TIN)
    b(-181, 181, -22, 1, 248, 267, BRICK)
    b(-122, 122, -13, 4, 250, 270, SOOT)
    e.sign("trams", 0, 12, 258, 208, 26)
    # A single caged light under the old municipal lettering.
    m.prop("props_c17/light_cagelight01_on", e.p(0, 8, 146), solid=0)
    m.lamp(e.p(0, 36, 136), (254, 149, 91), 41, 189)
    b(-6, -2, 7, 10, 145, 219, IRON)
    m.finish()
    fanlight(e)
    feeder(e)
    party_wall(m, lane)
    grime(m, lane)
    # The outside gate is also the run-out for the service walkway.
    for x, y in ((-1987, -1372), (-1922, -1261), (-1863, -1053), (-1811, -1392)):
        m.node(x, y, lane+12)


def party_wall(m, lane):
    """South return of the mustard building above the north depot road."""
    e = Elevation(m, (-2088, -983, lane), "south")
    b = e.band
    # The last three modest flats were built over a traction workshop.
    # High wired lights clear the moving body, only the gutter projects
    # into the swept envelope, above the overhead line.
    b(-4, 348, 0, 5, 6, 26, RUBBLE)
    b(-3, 349, -1, 8, 26, 34, ASHLAR)
    for x in (70, 179, 288):
        b(x-46, x+46, 0, 3, 88, 188, e.front(fit("brick/brickwall014b")))
        b(x-43, x+44, 2, 7, 99, 104, STONE)
        for u in (x-26, x, x+26):
            b(u-1, u+1, 3, 6, 105, 170, IRON)
        b(x-38, x+38, 3, 6, 130, 133, IRON)
    for x in (15, 124, 233, 342):
        b(x-6, x+6, 0, 7, 26, 266, BRICK)
        b(x-8, x+8, 1, 9, 213, 219, STONE)
    b(-4, 350, 0, 7, 195, 209, ASHLAR)
    b(-5, 351, 0, 10, 206, 210, STEEL)
    b(-4, 350, -6, 10, 266, 278, STONE)
    b(-4, 350, -7, 14, 273, 277, STEEL)
    # The gable already has dressed plaster. Set the windows right into
    # that wall and fix the feeder straps back to the same face.
    for left in (19, 219):
        for h in (304, 442):
            b(left, left+114, -3, 4, h, h+138, e.front(fit(BT+"005d")))
            b(left+11, left+103, 4, 13, h+19, h+23, ASHLAR)
        b(left, left+114, -3, 4, 587, 652, e.front(fit(BT+"005e")))
    for h, d in ((580, 16), (652, 22)):
        b(-11, 356, -4, d, h, h+8, ASHLAR)
        b(-13, 358, -4, d+3, h+8, h+13, STEEL)
    # Vertical feeder clips. Terminate the cross wires above head level.
    for u in (154, 193):
        b(u-4, u+4, -3, 17, 274, 553, ZINC)
        for top in (287, 406, 536):
            b(u-5, u+5, 3, 18, top, top+4, STEEL)
        b(u-7, u+7, -3, 24, 278, 287, IRON)
    # Mounted on the crown. Old insulators and oxide runs mark the
    # feeder above the north road.
    b(126, 219, 0, 48, 250, 258, IRON)
    for u in (149, 196):
        m.girder("yz", (-987, lane+223), (-1023, lane+251), u-2090, u-2086, 5, STEEL)
        m.prop("props_c17/substation_transformer01d", e.p(u, 28, 287), -90, solid=0)
    m.finish()


def grime(m, lane):
    def mark(at, name):
        m.entity("infodecal", at, texture="decals/"+name)
    # Rust drips from the transformer bracket. Paper has blown into
    # the lee of the boarding step and oil collects between the rails.
    mark((-2042, -1373, lane+60), "decalsigndanger001c")
    mark((-1911, -983, lane+90), "decalstain011a")
    mark((-1828, -983, lane+65), "decalstain002a")
    mark((-2021, -1054, lane+1), "decalstain006a")
    mark((-1572, -1220, lane+1), "decalstain008a")
    mark((-1433, -1358, lane+6), "trashdecal03a")
    mark((-2003, -1444, lane+6), "decalstain003a")
