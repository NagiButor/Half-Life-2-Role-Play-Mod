"""Shared sightlines through the front doors. Coordinates relative to Window 2."""
from __future__ import annotations

from architecture import Surface, fit, sides
from foundry import path as casting
from railway import IRON, NEUTRAL, WARM, STEEL


def control(m, y, z, kind):
    """Keep the stock wayfinding legible on the shallow steel housings."""
    number, w, h, depth = {"security": ("02", 116, 31, 5),
                           "plaza": ("03", 137, 33, 6)}[kind]
    # The letters occupy the middle strip of the 128 by 64 texture.
    # Retain their aspect and crop only the blank metal at top and foot.
    strip = round(128*h/w)
    face = Surface("props/sign_trainstation"+number, sy=(64-strip)/2, fit=(128,strip),
                   period=(128,64))
    m.trim((-w/2,y-depth,z-h/2), (w/2,y,z+h/2), sides(IRON,north=face), 8)


def signs(m, centre):
    # The stiles and picture rail are part of the three modelled surrounds.
    # Fit each timber board inside its rebate. The folded requisition strip
    # sits proud of the middle bay, hiding the old inscription.
    for sign, index in ((1,"1"),(-1,"3")):
        y = centre+sign*136
        panel = fit("city27/rail/cash_"+index,1024,256)
        m.trim((545,y-60,114), (547,y+60,140), sides(IRON,west=panel), 4)
    m.trim((539,centre-61,114), (547,centre+61,140),
           sides(IRON,west=fit("city27/rail/bureau",1024,256)), 4)


def shutters(m, centre):
    # Former foreign exchange, sealed from inside. The old blind was taken
    # out and the glazing backed with the remains of the bill posting wall.
    y = centre+136
    m.trim((562,y-32,42), (566,y+32,108),
           sides(IRON, west=fit("props/paperposter008a",512,512), east=fit("metal/metalshutters001a",256,256)),8)
    # Glazing stops inside the central rebates. Fit two lights in the
    # old exchange, and use the same lead height as on both sidelights.
    pane = Surface("glass/glasswindow008d", sx=64, fit=(128,128), period=(512,128))
    m.trim((560,y-31,42), (561,y+31,108), sides(IRON, west=pane, east=pane), 8)
    m.trim((551,y-28,42), (560,y+28,46), IRON)
    # The other bay is still used by night-shift workers. The notice is
    # pinned to the shutter, clear of the speaking grille and bottom bar.
    y = centre-136
    blind = fit("metal/metaldoor032a")
    m.trim((560,y-32,42), (563,y+32,108), sides(IRON,west=blind,east=blind),8)
    m.trim((551,y-28,42), (560,y+28,46), IRON)
    m.trim((559,y-15,48), (560,y+11,74),
           sides(STEEL,west=fit("city27/rail/shift_return",512,512)),4)


def line(m, centre, *, outside=False):
    # The rail ends just under the ledge at x=537. Judit's mark and the
    # return from the phones are 31 HU clear of the capped rail. There is
    # no third lane obstructing the turn around the two arcade piers.
    for dy, end in ((50,"lamp"),(-50,"cap")):
        y = centre+dy
        collision = 0 if outside else 6
        m.prop("props_trainstation/handrail_64decoration001a", (505,y,19),90,solid=collision)
        m.prop(casting("booking_"+end),(469,y,0),solid=collision)
    m.lamp((464,centre+50,74), (255,220,166), 11, 90)
    m.prop("props_c17/light_cagelight02_on", (547,centre,106),180, solid=0)
    m.lamp((506,centre,95), NEUTRAL, 43, 164)
    if not outside:
        m.lamp((564,centre-32,75), WARM, 9, 110)
        # Discarded chits collect against the side of the closed counter.
        m.entity("infodecal", (500,centre-150,.5), texture="overlays/rationpapers01")
