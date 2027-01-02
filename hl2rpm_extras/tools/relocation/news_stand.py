"""Civic bookstall taken over as Lev's letter drop.

Use the same counter and skyline from the main concourse and the square.
Only the square has a door pocket, a keyed leaf and the playable interior.
"""
from architecture import Surface, fit, sides
from civic import enamel
from facades import Elevation, TIN
from foundry import path as casting
from railway import IRON, NAVY, STEEL, TIMBER

PINE = "wood/woodwall009a"


def counter(m, where, *, distant=False):
    e = Elevation(m,where,"north")
    b = e.band
    x, y, z = where
    for key in ("news_display","news_name","news_roof"):
        m.prop(casting(key),where,180,solid=6 if key=="news_roof" and not distant else 0)
    # Keep the transom over the full serving aperture opaque, down to the
    # rolled frame. The fascia runs in front of the inside lining.
    b(-58,58,-10,-2,97,116,PINE,12)
    b(-58,58,-11,-2,0,39,IRON,12)
    for side in (-1,1):
        a,c = sorted((42*side,58*side))
        b(a,c,-7,-2,43,97,NAVY,12)
        # The inner return is behind the glass rack. Give each curved end
        # a bevelled solid for bullets and contacts instead of clipping
        # the whole display to one huge box spanning the clerk's window.
        poly = [(58,3),(70,5),(82,12),(90,22),(94,38),(87,38),(58,11)]
        face = [(x-side*u,y-v) for u,v in poly]
        for start,end in ((0,39),(43,116)):
            m.detail.append(m.prism("xy",face,z+start,z+end,PINE,12))
    # Rolled edge in front of the till. Stop before the sliding leaf.
    curve = [(58,15),(72,11),(84,2),(92,-10),(96,-21),(96,-38)]
    # Separate the straight piece from the wing shelves so the serving
    # edge never needs a concave BSP face.
    # The clerk can wipe this sheet clean. Centre the folded edges of
    # the zinc on the joins to the timber cheeks in both map origins.
    sheet = Surface("metal/metalwall086a",.24,.24,
                    sx=(256-x/.24)%512,sy=(25+(y+15)/.24)%512)
    b(-58,58,-20,15,39,43,sides(TIMBER,top=sheet,north=STEEL),8)
    b(-58,58,15,17,39,42,STEEL,8)
    for side in (-1,1):
        cheek = [(x-side*u,y+v) for u,v in [*curve,(87,-38),(58,-20)]]
        m.detail.append(m.prism("xy",cheek,z+39,z+43,TIMBER,8,edge=STEEL))
    if distant:
        b(-96,96,-152,-38,0,116,TIN,32)
    else:
        # The back kerb finishes flush against the siding. Leave the
        # first four feet of each return free for the curved display.
        b(-96,96,-152,-143,0,116,
          sides(TIN,north=Surface("wood/woodwall016a",.2,.24,sy=24)),world=True)
        b(87,96,-143,-38,0,116,TIN,world=True)
        b(96,98,-152,-38,0,12,IRON)
        b(-96,96,-154,-152,0,12,IRON)
        # The varnished back of the old masthead shelters a noticeboard
        # facing the bench where people wait for their letters.
        enamel(m,"paper",(x,y-155,z+99),"south",144,18,thickness=3)
        b(-71,44,-155,-152,44,86,
          sides(IRON,south=fit("props/paperposter008a",512,512)),8)
        b(46,70,-153,-152,39,87,
          sides(IRON,south=fit("props/paperposter001b",256,512)),8)
        m.prop(casting("news_board"),(x,y-155,z+65),0,solid=0)
        from cab_post import back
        back(m,where)
        for h in (42,86):
            b(-72,45,-156,-152,h,h+2,STEEL,8)
        for u in (-73,44):
            b(u,u+2,-156,-152,44,86,STEEL,8)
        # A little tin hood keeps the winter rain off the posting wall.
        b(-77,77,-166,-152,109,111,STEEL)
        b(-77,77,-168,-166,107,111,NAVY)
    # The soffit has its own cover, continuous across the opening. Meet
    # the pressed canopy at 116 under its inner ring.
    pan = [(x-u,y-v) for u,v in ((-96,152),(-96,38),(-90,19),(-76,6),
                                 (-58,0),(58,0),(76,6),(90,19),(96,38),(96,152))]
    shell = m.prism("xy",pan,z+116,z+119,PINE,16,edge=IRON)
    (m.detail if distant else m.solids).append(shell)
    m.finish()
