"""Former railway hotel at the west end of Terez.

The camera reads the gable from the platform, the bowed corner and
abandoned sign from the bridge, and the commandeered entrance from
the repair yard. The wing beyond the elbow of the cafe was swallowed
by the power house. Its windows only resume above the workshop roof.

The arc is common to the mapper and the Blender authoring script.
"""
from math import asin, cos, degrees, sin

LOT=(-1740,-980)
WIDTH,DEPTH=1022,410
CENTRE,HALF,RISE=384,260,40
R=(HALF**2+RISE**2)/(2*RISE)
SWEEP=asin(HALF/R)
STEP=2*SWEEP/5
FRONT=RISE+6
BASE=156
CROWN=574
DIVIDE=662
SIGN="props/sign_hotel01a"


def point(angle,d=0.):
    """Offset positive towards the street. Units in the elevation plane."""
    return (R+d)*sin(angle),FRONT-R+(R+d)*cos(angle)


def rooms():
    for i in range(-2,3):
        x,v=point(i*STEP)
        yield i,CENTRE+x,v,90+degrees(i*STEP)


def cast(e,key,u,v,z,light,angle=90,**args):
    from foundry import path
    e.m.prop(path("hotel_"+key),e.p(u,v,z),angle,lightingorigin=light,solid=0,**args)


def elbow(e):
    from architecture import fit, sides
    from railway import IRON
    # The sign is seen broadside from the deck and the turning car,
    # edge-on from the courtyard. Face both ways on the same housing.
    u,z=118,205
    e.band(u-6,u+6,53,128,z,z+286,
           sides(IRON,north=fit(SIGN,128,512),south=fit(SIGN,128,512)),16)
    cast(e,"vane",u,0,z,"hotel_cafe")


def street(e):
    from architecture import Surface, fit
    from railway import ASHLAR, GRANITE, IRON, RUBBLE, STEEL, STONE
    b,m=e.band,e.m
    # Retain the two old cafe lights in the corner. The cash desk is
    # closed off behind a roller shutter, while the lobby was taken over.
    pane="storefront_template/storefront_template001"
    shutter="metal/metalshutters001a"
    for left,right,finish in ((28,112,"a"),(140,228,"b"),(244,314,"blind"),
                              (455,532,"d"),(548,641,"blind")):
        b(left,right,0,10,0,17,RUBBLE)
        b(left,right,0,15,17,22,GRANITE)
        if finish=="blind":
            b(left,right,0,6,22,113,e.front(Surface(shutter,.29,.29),STEEL))
            b(left,right,6,12,22,26,IRON)
        else:
            b(left,right,0,5,22,113,e.front(fit(pane+finish),STEEL))
        b(left,right,0,9,113,139,e.front(fit(pane+"g"),STEEL))
    # The entrance is kept on its own historical axis. The workshop
    # canopy begins 49 units away from the last pier.
    for lo,hi in ((0,28),(112,140),(228,244),(314,334),(434,455),(532,548),(641,DIVIDE)):
        b(lo,hi,0,15,0,26,RUBBLE)
        b(lo,hi,0,12,26,109,ASHLAR)
        b(lo,hi,0,14,109,139,STONE)
    b(334,434,0,22,0,5,GRANITE)
    # The paired doors predate the street closures. Use the centre
    # of the historic exterior-door sheet, without its painted wall.
    leaf=Surface("building_template/building_template014i",sx=129,sy=66,
                 fit=(254,444),period=(512,512))
    b(352,416,0,5,5,113,e.front(leaf,IRON))
    for lo,hi in ((334,352),(416,434)):
        b(lo,hi,0,9,5,113,ASHLAR)
        b(lo+3,hi-3,9,11,12,102,RUBBLE)
    b(334,434,0,6,113,139,e.front(fit(pane+"d"),IRON))
    b(334,434,6,14,113,117,STEEL)
    # The lock straddles the meeting stiles, its bar sunk into the
    # doors, as on the entrance stock around Station Plaza.
    # Sample the portico outside the lock. Its model origin is
    # recessed into the timber and cannot provide a valid light sample.
    m.entity("info_lighting",e.p(384,46,64),targetname="hotel_lock")
    m.prop("props_combine/combine_lock01",e.p(384,5,57),270,solid=0,
           lightingorigin="hotel_lock",fademindist=785,fademaxdist=1069)
    # A single official sheet was pasted across the old booking pane.
    # Put it on the pane, clear of the transom and frame.
    b(474,510,5,5.67,32,104,e.front(fit("props/paperposter001b",256,512)))
    b(0,DIVIDE,0,15,139,147,ASHLAR)
    b(0,DIVIDE,0,18,147,153,STONE)
    b(0,124,0,15,153,160,ASHLAR)
    b(644,DIVIDE,0,16,153,156,STONE)
    for u in (70,183):
        b(u-34,u+34,9,13,111,133,IRON)
        m.prop("props_c17/awning002a",e.p(u,27,117),0,solid=0,skin=2)
    m.entity("infodecal",e.p(268,7,61),texture="decals/decalstain009a")
    e.rainwater(18,CROWN)
    m.finish()


def hotel(e, *, distant=False):
    from architecture import ND, Surface, fit
    from facades import BT, PITCH
    from railway import ASHLAR, IRON, STEEL, STONE
    assert e.face=="east"
    m,b=e.m,e.band
    # The stepped sill at the return belongs to underpass.court_return.
    # No blind windows, balconies or cornices behind the power house.
    # The south return is completely covered by the cafe, jambs and
    # attic. Suppress the buried plane that VBSP otherwise clips into a
    # zero-area winding at the cornice of the adjacent building.
    end=CENTRE-HALF
    b(0,end,-DEPTH,0,0,665,e.front(ND,BT+"005a"),40 if distant else 26,world=not distant)
    b(end,WIDTH,-DEPTH,0,0,665,e.front(Surface("plaster/plasterwall003b",.39,.39),BT+"005a"),
      40 if distant else 26,world=not distant)
    # The plaster runs through both wings. Window courses continue
    # across the bow. Short domestic casements above the workshop
    # belong to the service wing, with a single boarded room.
    render=Surface("plaster/plasterwall005a",.346,.346)
    for u,v in ((0,CENTRE-HALF),(CENTRE+HALF,WIDTH)):
        b(u,v,0,5,160 if u==0 else 276,574,render,24)
        b(u,v,5,14,430,438,ASHLAR,24)
        b(u,v,5,10,438,442,STONE,24)
        b(u,v,0,16,574,579,ASHLAR,24)
        b(u,v,0,20,579,583,STONE,24)
        b(u,v,0,13,583,586,ASHLAR,24)
        b(u,v,0,5,586,642,render,24)
        b(u,v,0,14,642,649,ASHLAR,24)
        b(u,v,0,18,649,655,ASHLAR,24)
        b(u,v,0,24,655,662,STONE,24)
        b(u,v,0,26,662,665,STEEL,24)
    for u in (65,721,839,957):
        for z in (160,298,436):
            if u==65 or z>=298:
                cast(e,"service",u,5,z,"hotel_yard" if u!=65 else "hotel_cafe")
        # Low attic vents. Let their solid reveals meet the course
        # above. No duplicate painted windows behind the new sashes.
        b(u-29,u+29,5,8,596,630,STONE)
        b(u-25,u+25,8,9,600,626,e.front(fit("metal/metalgrate017a",128,32),IRON))
        b(u-31,u+31,5,12,629,634,ASHLAR)
        b(u-31,u+31,5,12,591,596,ASHLAR)
    cast(e,"shutters",839,5,436,"hotel_yard")
    b(0,13,5,12,160,430,ASHLAR,24)
    b(0,13,5,12,442,CROWN,ASHLAR,24)
    for u,v in ((646,662),(1009,WIDTH)):
        b(u,v,5,13,284,430,ASHLAR,24)
        b(u,v,5,13,442,574,ASHLAR,24)
    b(646,DIVIDE,0,13,156,276,ASHLAR,24)
    b(646,WIDTH,5,13,276,284,STONE)
    m.entity("info_lighting",e.p(851,72,465),targetname="hotel_yard")
    # The roof was repaired in two campaigns. A blind party wall and
    # two different pitches are visible against the station clock.
    e.pitch(-6,670,-409,11,665,105,102,PITCH,end=49)
    e.pitch(670,WIDTH+10,-409,24,665,77,100,"metal/metalroof008a",end=50)
    e.stack(217,-235,767,width=46,height=77)
    e.stack(536,-199,767,width=46,height=49)
    e.stack(895,-175,741,width=29,height=86)
    m.entity("info_lighting",e.p(CENTRE,113,409),targetname="hotel_wall")
    m.entity("info_lighting",e.p(136,153,304),targetname="hotel_cafe")
    cast(e,"bow",CENTRE,0,BASE,"hotel_wall")
    for i,u,v,angle in rooms():
        cast(e,"lights",round(u,3),round(v,3),BASE,"hotel_wall",round(angle,4))
    elbow(e)
    if not distant:
        street(e)
    else:
        b(0,124,0,10,0,160,BT+"005c",48)
        b(124,DIVIDE,0,10,0,153,BT+"005c",48)
    m.finish()
