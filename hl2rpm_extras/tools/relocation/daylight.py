"""The shutter at the end of the tram line.

A small portrait atelier predates the inspection camera. The face looks
north into the recessed parcel between the labour office and the wall.
The daylight gallery, library and glass roof have independent sightlines.
From the hall only the upper outline and the oriel are legible.
"""
from architecture import Surface, fit, sides
from foundry import path
from railway import ASHLAR, GRANITE, IRON, NAVY, RUBBLE, STEEL, STONE, ZINC

LOT = (1682,-1688)
WIDTH, DEPTH = 632,381
PICTURES = ((117,63,2),(202,65,3))
DAYLIGHT = 316,300
PLASTER = "plaster/plasterwall009b"
MASONRY = "brick/brickwall034a"
SLATE = "metal/metalroof002a"
GLASS = "storefront_template/storefront_template001a"
SHADE = "metal/metaldoor032c"
PHOTO = "props/sign_foto01a"


def studio_prop(e, key, at, sample, **fade):
    """Place the light sample in the air in front of the joinery.

    The construction datum is flush with the masonry, sometimes even
    under the roof. Use a named sample for studio lighting and for the
    fallback when a static mesh does not have baked vertex colours.
    """
    target = "plate_" + key
    e.m.entity("info_lighting",e.p(*sample),targetname=target)
    e.m.prop(path("studio_"+key),e.p(*at),180,solid=0,lightingorigin=target,**fade)


def roof(e):
    """Separate the metal hips from the cast north-light frame."""
    # The full mansard also closes the two exposed strips of party wall.
    # A north cheek retreats 92 HU over a 116 HU rise.
    e.pitch(0,WIDTH,-DEPTH,12,628,116,92,SLATE,end=0,top=ZINC)
    e.band(0,WIDTH,-DEPTH,12,622,628,IRON,36)
    e.band(0,WIDTH,-DEPTH,19,614,622,STONE,36)
    e.band(0,WIDTH,0,12,605,614,MASONRY,36)
    e.stack(94,-227,744,width=36,height=71)
    e.stack(528,-254,744,width=51,height=43)
    studio_prop(e,"roof",(316,0,628),(316,35,684))


def street(e):
    b, m = e.band, e.m
    # Two old oak leaves with an iron latch sit well behind the jambs.
    saved = Surface("wood/wooddoor002a",sx=3,sy=67,fit=(250,442),period=(256,512))
    b(271,361,0,4,5,112,e.front(saved,IRON),12)
    b(271,361,0,17,0,5,GRANITE)
    studio_prop(e,"door",(316,0,0),(316,37,79))
    # Flat brushwork behind the physical case catches the sill and
    # feet. Leave the pins and the stock pictures free of the glass.
    b(88,232,0,14,0,25,RUBBLE)
    b(92,228,0,10,25,109,"wood/woodwall002a",12)
    b(94,226,10,11,87,104,e.front(fit(SHADE),IRON),12)
    b(147,173,10,10.5,47,82,"plaster/plasterwall003b",8)
    studio_prop(e,"case",(160,0,27),(160,34,68),fademindist=1360,fademaxdist=1730)
    # The former clients are old studio portraits. The hooks between
    # them are empty. Their stains and screw heads remain on the felt.
    for u,z,skin in PICTURES:
        m.prop("props_c17/frame002a",e.p(u,10.69,z),90,skin=skin,solid=0,
               kind="dynamic_override",DisableBoneFollowers=1,
               fademindist=980,fademaxdist=1350)
    b(89,232,0,13,113,138,IRON)
    b(92,229,13,14,115,136,e.front(fit("metal/metalwall077a"),STEEL),12)
    # The proof cabinet interrupts one side of an older stone arch.
    for u,v in ((0,88),(232,253),(379,396),(603,632)):
        b(u,v,0,12,0,29,RUBBLE)
        b(u,v,0,9,29,139,ASHLAR)
        b(u,v,0,14,139,149,STONE)
    b(20,80,9,11,36,131,e.front(fit("plaster/plasterwall036a"),MASONRY),16)
    m.entity("infodecal",e.p(49,12,79),texture="decals/decalstain001a")

    # The former walk-in shop has been closed from the inside.
    # The first shutter is down. A strip of painted-out glass remains
    # visible under the second one. The third was boarded and posted.
    for u,v in ((396,467),(474,537),(544,603)):
        b(u,v,0,13,0,19,RUBBLE)
        b(u,v,0,17,19,24,STONE)
        if u==544:
            b(u,v,0,7,24,106,e.front(fit("wood/wooddoor042a"),MASONRY))
            m.entity("infodecal",e.p(572,8,58),texture="decals/decal_posters002a")
        else:
            low=24 if u==396 else 49
            if low>24:
                b(u,v,0,4,24,low,e.front(Surface(GLASS,.157,.21),IRON))
            b(u,v,0,6,low,106,e.front(Surface(SHADE,.23,.223),IRON))
            b(u,v,6,12,low,low+4,IRON)
        b(u,v,0,8,106,139,e.front(fit(GLASS,512,512),IRON))
    for u in (467,537):
        b(u,u+7,0,17,0,139,NAVY)
    b(395,604,0,19,103,107,IRON)
    b(395,604,0,19,138,143,STEEL)
    # Wind strip and two side stays anchor the rolled fabric. The
    # lowest corner is over a hundred units above the pavement.
    b(396,528,8,12,120,138,IRON)
    m.prop("props_c17/awning001a",e.p(462,26.2,122),90,solid=0)
    b(0,250,0,15,149,156,MASONRY)
    b(382,632,0,15,149,156,MASONRY)

    # The projecting sign can be read along the pavement, before the
    # observer turns into the recess. Broad face is mounted below the
    # iron bracket. Neither the display nor the sign blocks headroom.
    for y in (27,85):
        b(238,241,y,y+3,147,156,IRON)
    b(236,243,18,94,156,161,STEEL)
    b(236,243,18,94,108,147,IRON)
    x,y,z=e.p(239,56,127)
    for a,c,side in ((x-5,x-4,"west"),(x+3,x+4,"east")):
        m.trim((a,y-37,z-18),(c,y+37,z+19),sides(IRON,**{side:fit(PHOTO,256,128)}),8)
    # Drain into the left kerb, clear of the corner loggia above.
    e.rainwater(9,537)
    m.finish()


def house(e, *, distant=False):
    """Same roofline from the station and the square."""
    assert e.face=="north"
    b, m = e.band,e.m
    # Corner quoin returns do not project across the neighbour's sill.
    b(0,WIDTH,-DEPTH,0,0,614,e.front(Surface(PLASTER,.31,.309),MASONRY),
      40 if distant else 26,world=not distant)
    roof(e)
    b(0,WIDTH,0,18,156,161,STONE,32)
    b(0,WIDTH,0,14,291,300,STONE,32)
    studio_prop(e,"sashes",(DAYLIGHT[0],0,DAYLIGHT[1]),(316,58,393))
    studio_prop(e,"attic",(316,0,482),(316,51,561))
    studio_prop(e,"wings",(316,0,160),(316,56,247))
    for x0,x1 in ((0,31),(601,632)):
        b(x0,x1,0,6,161,605,MASONRY,32)
        b(x0,x1,6,10,303,457,ASHLAR,24)
    for lo,hi in ((0,135),(497,632)):
        b(lo,hi,0,10,470,477,STONE,32)
        b(lo,hi,0,16,477,484,ASHLAR,32)
    for u in (11,621):
        b(u-10,u+10,6,11,162,291,ASHLAR,24)
        b(u-10,u+10,6,11,495,605,ASHLAR,24)
    if not distant:
        street(e)
    else:
        b(0,WIDTH,0,9,0,156,SHADE,48)
    m.finish()
