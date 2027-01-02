"""West telephone exchange, maintenance frontage on the viaduct court.

The public doors used to open on the interrupted cross street. The lower
level of the cable hall now abuts the concrete headwall. A bypass at the
side of the stripped call office survives on the railway clock pair.
"""
from math import cos, pi, sin

from architecture import fit, fitted_panel
from facades import Elevation, SEAM, TIN
from foundry import path
from railway import ASHLAR, BRICK, CORNICE, IRON, NAVY, PUBLIC, RUBBLE, STEEL, STONE, ZINC

LOT = (-2294,772)
BAYS = (151,265,379,493)
MASONRY = "brick/brickwall003a"
ENAMEL = "brick/brickwall038c"
CABINET = "props_trainstation/payphone001a"
JACK = "sq_test_pair"
PHONE = "sq_trunk"
ORIGIN = 645
# The attachment plane of the payphone is 9.59 HU behind its origin.
# Each cabinet is seated on a timber backboard, just off the repair coat.
CALL = 680
HOOK = (CALL, .5, 36.25)
TEST = (ORIGIN, 1, 57)
LEVER = "sq_pair_switch"
PLATE = 18
SILL = 205
STOREY = 158


def casting(e, name, u, v, z, light, turn=0):
    e.m.prop(path("switch_"+name),e.p(u,v,z),turn,solid=0,lightingorigin="sw_"+light)


def spandrel(e, mid, reach, spring, rise, high, back, front, end, material=MASONRY):
    """Cut the masonry to the arc. The stone moulding covers each arris.

    These are flat spandrels, never a staircase of little rectangles.
    At the right return the same local drawing runs in the YZ plane.
    """
    along = e.face == "south"
    axis, cross = (0,1) if along else (1,0)
    lo,hi=sorted((e.p(0,back,0)[cross],e.p(0,front,0)[cross]))
    rim=[(mid+round(reach*cos(pi*i/end)),spring+round(rise*sin(pi*i/end)))
         for i in range(end+1)]
    for (l,a),(r,b) in zip(rim,rim[1:]):
        coords=[(e.p(x,0,0)[axis],e.xyz[2]+z) for x,z in
                ((l,a),(r,b),(r,high),(l,high))]
        e.m.detail.append(e.m.prism("xz" if along else "yz",coords,lo,hi,material,24))


def opening(e,u,reach,base,spring,rise,cap,back,face=0):
    """The edges of the gauged arch align with the extruded stone hood."""
    spandrel(e,u,reach,spring,rise,cap,back,face,6 if rise<20 else 8)
    if base>spring:
        raise ValueError("inverted window")


def hall(e):
    m,b=e.m,e.band
    # The first 70 HU belong to the retaining wall. The party wall behind
    # the hill and the continuous brick spine close the occupied volume.
    b(70,550,-502,-20,0,507,MASONRY,32,world=True)
    b(550,740,-502,-176,0,500,MASONRY,32,world=True)
    b(70,94,-20,0,0,507,BRICK,32)
    b(70,550,-20,0,507,513,CORNICE,24)
    m.entity("info_lighting",e.p(307,78,361),targetname="sw_gallery")
    m.entity("info_lighting",e.p(387,82,76),targetname="sw_base")
    # The accumulator room needs ventilation. Two iron grilles face the
    # yard, away from the former public entrance. A trolley fits the doors.
    b(94,110,-20,0,0,145,MASONRY)
    b(110,221,-20,0,119,145,MASONRY)
    b(221,550,-20,0,0,38,MASONRY)
    # The jamb fills u=221..231. Stop the return at its outer edge,
    # otherwise the sill cuts the dressed reveal 30 HU above the walk.
    b(231,550,0,7,0,25,RUBBLE)
    b(231,550,0,10,25,30,ASHLAR)
    b(221,550,-20,0,125,145,MASONRY)
    for a,c in ((221,275),(369,420),(514,550)):
        b(a,c,-20,0,38,125,MASONRY)
    for u in (322,467):
        opening(e,u,47,38,103,9,125,-20)
        casting(e,"grille",u,0,38,"base")
    b(110,221,-20,-12,4,119,e.front(fitted_panel("metal/metaldoor001a"),IRON))
    b(110,221,-20,13,0,4,STONE)
    b(98,233,0,9,119,130,STONE)
    for u in (105,226):
        b(u-5,u+5,0,7,0,119,e.dado(0,119))
    # Occupation hardware over the central joint, in the same mount as
    # the door at the requisitioned hotel, facing straight into the lane.
    m.prop("props_combine/combine_lock01",e.p(165.5,-10,60),180,solid=0,
           lightingorigin="sw_base",fademindist=785,fademaxdist=1069)
    b(240,268,0,1,45,101,e.front(fit("props/paperposter003a",256,512)))
    m.finish()
    # A common wall datum for all spandrels preserves mortar courses.
    b(94,550,-20,0,145,172,MASONRY,24)
    b(94,550,0,11,145,153,CORNICE,24)
    b(94,550,0,14,153,158,ZINC,24)
    # Carry the central pier through the spandrel. Otherwise VBSP
    # merges four bays, then splits off a collinear winding when it
    # stitches all the voussoirs along the horizontal mortar joint.
    for low,high in ((286,338),(495,507)):
        b(94,317,-20,0,low,high,MASONRY,24)
        b(317,327,-20,0,low,high,BRICK,24)
        b(327,550,-20,0,low,high,MASONRY,24)
    b(94,550,0,4,298,304,ASHLAR,24)
    for u in BAYS:
        for base,spring,rise,top in ((172,267,11,286),(338,453,32,495)):
            for a,c in ((u-57,u-39),(u+39,u+57)):
                b(a,c,-20,0,base,top,MASONRY,24)
            opening(e,u,39,base,spring,rise,top,-20)
        casting(e,"lights",u,0,0,"gallery")
    for u in (94,208,322,436,544):
        b(u-5,u+5,0,6,158,298,BRICK,24)
        b(u-5,u+5,0,8,304,493,BRICK,24)
        b(u-6,u+6,0,11,493,501,STONE)
    # Two lower sashes got blackout boards when the line was taken.
    # One is clear of the left bay. Do not overlap their centre stiles.
    for u,h in ((265,36),(493,61)):
        b(u-34,u+34,-6,-3,174,174+h,NAVY)
        b(u-36,u+36,-3,0,173+h,176+h,STEEL)
    b(70,550,0,13,501,507,ASHLAR)
    b(70,550,0,18,507,513,STONE)
    b(70,550,-502,18,513,518,TIN,32)
    # A lower hipped ridge terminates against the stair rather than
    # passing through it. The boiler flue is on the alley end.
    e.pitch(70,549,-501,18,518,67,102,SEAM,end=43)
    e.stack(157,-267,582,width=50,length=41,height=85)
    e.stack(201,-267,582,width=30,length=41,height=55)
    m.finish()


def landings(e,start,end,plane,light,turn):
    """Match the two return mouldings to the south face at their mitre."""
    b=e.band
    centre=(start+end)//2
    backing=plane-20
    def skin(a,c,lo,hi,finish=MASONRY):
        b(a,c,backing,plane,lo,hi,finish,24)
    skin(start,end,114,SILL)
    for j in range(2):
        sill=SILL+STOREY*j
        for a,c in ((start,centre-45),(centre+45,end)):
            skin(a,c,sill,sill+130)
        # The central bearing between fanlights is hidden by the mullion.
        for u in (centre-23,centre+23):
            opening(e,u,22,sill,sill+100,22,sill+130,backing,plane)
        skin(centre-1,centre+1,sill,sill+130,BRICK)
        casting(e,"steps",centre,plane,sill,light,turn)
        base=sill+130
        if not j:
            skin(start,end,base,sill+STOREY)
    skin(start,end,base,538)
    for u in (start+11,end-11):
        b(u-9,u+9,plane,plane+6,124,518,BRICK,24)
        b(u-10,u+10,plane,plane+9,518,528,CORNICE)
    # Deep set narrow limestone strips pick up the light as the player
    # emerges from the arch. The sill/cornice return is a separate solid.
    for lo,hi,v,tex in ((114,124,11,STONE),(528,538,11,ASHLAR)):
        b(start,end,plane,plane+v,lo,hi,tex)


def stair(e):
    m,b=e.m,e.band
    # A square pier sits against the cable hall. Each outer side of the
    # stair is pierced on the way round to the station, not the blind
    # party wall further up the street.
    b(550,720,-176,-20,0,538,MASONRY,32,world=True)
    b(550,720,-20,-2,114,538,MASONRY,32)
    b(550,740,-176,18,538,548,STONE,24)
    b(720,740,-176,-168,0,538,BRICK,24)
    # The main facade returns 20 HU to meet the side wall.
    b(720,740,-20,-2,114,538,MASONRY,24)
    m.entity("info_lighting",e.p(645,65,299),targetname="sw_stair")
    m.entity("info_lighting",e.p(828,-51,282),targetname="sw_return")
    m.entity("info_lighting",e.p(705,78,660),targetname="sw_crown")
    landings(e,550,740,PLATE,"stair",0)
    side=Elevation(m,e.p(740,0,0),"east")
    landings(side,20,168,0,"return",90)
    for lo,hi,v,tex in ((114,124,11,STONE),(528,538,11,ASHLAR)):
        side.band(-29,20,0,v,lo,hi,tex)
    # A continuous course down the corner. Stop short of the coping
    # as well as the projecting ashlar at shoulder level.
    side.band(-18,20,0,6,124,518,BRICK,24)
    side.band(-18,20,0,9,518,528,CORNICE)
    casting(e,"dial",645,PLATE,161,"stair")
    casting(e,"crown",645,-79,548,"crown")
    # The old bill site still points towards the station. The paper lies
    # flat on the short return, away from the pressure of the arcade.
    side.band(20,168,-20,0,0,114,ENAMEL)
    side.band(20,168,0,6,0,20,RUBBLE)
    side.band(20,168,0,8,20,25,STONE)
    m.entity("infodecal",side.p(90,1,70),texture="decals/decal_posters001a")
    # Brick and lime at the two ends of the bay extend to the ground.
    for a,c in ((550,575),(715,740)):
        b(a,c,-20,18,0,114,BRICK)
        b(a,c,18,24,0,20,RUBBLE)
        b(a,c,18,25,20,25,STONE)
        b(a,c,18,21,25,109,e.dado(25,109))
        b(a,c,18,26,109,114,CORNICE)
    side.band(-18,20,0,6,0,20,RUBBLE)
    side.band(-18,20,0,8,20,25,STONE)
    side.band(-18,20,0,3,25,109,e.dado(25,109))
    side.band(-18,20,0,8,109,114,CORNICE)
    m.finish()


def booths(e):
    """Trace the clock cable to the test handset. No network dial tone."""
    m,b=e.m,e.band
    p=e.p
    b(575,715,-20,-12,0,114,ENAMEL)
    b(575,715,-12,-9,0,18,RUBBLE)
    b(582,708,-12,-9,23,84,"wood/woodwall006a")
    b(580,710,-12,-6,84,87,STEEL)
    b(575,715,-12,12,107,114,NAVY)
    # The original shade and its stays are mounted in the old pier
    # sockets. The cantilever projects over both public instruments.
    m.entity("info_lighting",p(645,55,64),targetname="sw_calls")
    casting(e,"shelter",645,-6,111,"calls")
    for u in (610,CALL):
        m.prop(CABINET,p(u,HOOK[1],HOOK[2]),270)
    from cradle import receiver, MOTION
    receiver(m,p(*HOOK),270,"sq_hook",PHONE,taps=True)
    # The lever's +X axis faces the street. The stem clears the backing
    # in both stops. The projecting lower contact is clear of the dial.
    m.prop("props_mining/switch01",p(ORIGIN,-6.88,57),270,kind="dynamic",name=LEVER,
           solid=0,DefaultAnim="idleUp",HoldAnimation=1,lightingorigin="sw_calls")
    m.entity("ambient_generic",p(ORIGIN,4,57),targetname="sq_pair_click",
             radius=183,health=6,message="buttons/lightswitch2.wav",spawnflags=48)
    m.prop("props_lab/walllight001a",p(645,-11.75,97),90,solid=0)
    m.lamp(p(645,7,95),PUBLIC,31,137)
    # The use volumes sit just beyond the lever and receiver, clear
    # of the factory payphone collision. No button on the stripped set.
    for u,v,z,w,h,name in ((CALL,14,51,11,17,PHONE),(*TEST,9,14,JACK)):
        control = MOTION+",rpm_control:Telephone" if name == PHONE else "rpm_control:Line switch"
        m.entity("func_button",p(u,v,z),targetname=name,spawnflags=1025,ResponseContext=control,
                 sounds=0,wait=.72,children=[m.brush(p(u-w,v+1,z-h),p(u+w,v-2,z+h),
                                                  "tools/toolsinvisible")])
    for tag,radius,level in (("bell",373,7),("line",215,9)):
        m.entity("ambient_generic",p(CALL,16,55),targetname="sq_pair_"+tag,
                 radius=radius,health=level,message="city27/west/"+tag+".wav",spawnflags=48)
    from luggage import LINE_WORDS
    for j,(_,hold,line) in enumerate(LINE_WORDS):
        m.entity("game_text",p(660,16,56+j),targetname=f"sq_pair_word{j}",
                 message=line,color="245 230 187",x=-1,y=.71,effect=0,
                 channel=3,fadein=.04,fadeout=.09,holdtime=hold,spawnflags=1)
    m.finish()


def exchange(e):
    if e.face!="south" or e.xyz[:2]!=LOT:
        raise ValueError("telephone exchange needs the south court")
    hall(e)
    stair(e)
    booths(e)
