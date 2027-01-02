"""Curb and daylight opening over the public booking hall, measured from the street doors."""
from architecture import SKY, Surface, sides
from railway import BRICK, CEILING, ZINC
from foundry import path


AXIS = 318
HALF = 144
DEPTH = 132
WALL = 16
SOFFIT = 202
PANE = 290
COVER = 326


def slab(m, entry, start, end, height, finish):
    """The load-bearing ceiling returns around the plaster hood.

    The street's VIS boundary runs through the northern bay. Splitting
    each strip at its own footprint keeps the shaft open across the line.
    """
    x0, y0 = start
    x1, y1 = end
    near = entry+AXIS-DEPTH
    far = entry+AXIS+DEPTH
    if x0 >= -HALF or x1 <= HALF or y1 <= near or y0 >= far:
        raise ValueError("slab does not contain a span of the booking lantern")
    def place(l, a, r, b):
        if a < b:
            m.structural((l,a,SOFFIT),(r,b,height), sides(finish,bottom=CEILING))
    place(x0,y0,-HALF,y1)
    place(HALF,y0,x1,y1)
    place(-HALF,y0,HALF,near)
    place(-HALF,far,HALF,y1)


def curb(m, entry, *, boundary=None):
    """The room seen from the square keeps a closed VIS envelope.

    The station has an exterior roof and an open sky above the glass.
    On the square the tall stone elevation already wraps three sides of
    the well up to the edge of the exterior map. Close the rest in world
    solids. Neither the pane nor a static model can seal a BSP.
    """
    b = m.structural
    near,far = entry+AXIS-DEPTH, entry+AXIS+DEPTH
    outer = HALF+WALL
    if boundary is None:
        y0, base, top = near-WALL, 224, PANE+8
        b((-HALF,y0,base),(HALF,near,top),ZINC)
    else:
        if not near < boundary < far:
            raise ValueError("street boundary misses the light well")
        y0, base, top = boundary, 218, COVER
        b((-HALF,near,314),(HALF,boundary,391),sides(BRICK,bottom=SKY))
        b((-HALF,boundary,314),(HALF,far,COVER),sides(BRICK,bottom=SKY))
    for l,r in ((-outer,-HALF),(HALF,outer)):
        b((l,y0,base),(r,far+WALL,top),ZINC)
    b((-HALF,far,base),(HALF,far+WALL,top),ZINC)


def rear_sky(m, boundary, top):
    # The shaft straddles the sky seal. A single old brush across the
    # back of the frontage would bisect the hanging rod and the glass.
    edge = HALF+WALL
    for left, right, low in ((-560,-edge,218), (-edge,edge,COVER), (edge,560,218)):
        m.structural((left,boundary,low),(right,boundary+16,top),SKY,64)


def lantern(m, entry):
    y = entry+AXIS
    # One continuous sheet of dirty glass. The ribs and rolled flanges
    # on its underside carry the pane without a second layer of transparency.
    # Use clear industrial glass. The rectangular leadwork in 008d
    # belongs to the sidelights, not to the radial bars in this roof.
    pane = Surface("glass/glasswindowbreak070a", .35, .35)
    m.trim((-HALF,y-DEPTH,PANE),(HALF,y+DEPTH,PANE+4),sides(bottom=pane),16)
    m.prop(path("booking_lantern"),(0,y,SOFFIT),solid=0)
    m.finish()
    clock_pair(m, y)


def clock_pair(m, y):
    from station_clock import clock
    # 64 HU dials. Face glass at local +2, back at -2. The bearing
    # lands 3.32 units either side of the central plane of the drum.
    for side, key in ((1,"arrivals"), (-1,"departures")):
        clock(m, "booking_"+key, (0,y+5.32*side,SOFFIT-15), 90*side)
