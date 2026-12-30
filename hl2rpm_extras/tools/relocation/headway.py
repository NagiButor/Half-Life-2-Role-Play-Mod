"""The impound on the quarry road, cut into the abandoned loading apron.

The confiscation pen plugs into the existing restrictor feeder. The
lineman can isolate that spur from the screen house above the exchange.
Keep the works road across the front free for an occupied two-way lane.
"""
from architecture import Surface, out, sides
from civic import INVISIBLE
from crossing_house import p as house
from foundry import path

GATE = (13081, -4170, 138)
HAMMER = (13160, -3710, 138)
TRAILER = (12828, -4150, 138)
CELL = (13134, -4170, 152)
REFUGE = (13027, -3881, 145)
LOAD = "hb_field"
GENSET = "hb_feed"
DRIVE = "hb_hammer"
FUSE = "hb_shunt"
BOARD = "hb_record"
EXCHANGE = "hb_exchange"
VERMIN = ("hb_burrow_east", "hb_burrow_west")
COMBINE = "props_combine/"
FIELD = "effects/combineshield/comshieldwall"


def button(m, key, pos, size):
    lo = tuple(p-q/2 for p,q in zip(pos,size))
    hi = tuple(p+q/2 for p,q in zip(pos,size))
    m.entity("func_button",pos,targetname=key,spawnflags=1025,wait=.6,sounds=0,
             children=[m.brush(lo,hi,INVISIBLE)])


def tether(m, key, points, slack=20, width=1.33):
    for i,point in enumerate(points):
        final = i+1==len(points)
        m.entity("keyframe_rope" if final else "move_rope",point,targetname=key+str(i),
                 NextKey="" if final else key+str(i+1),Slack=slack,Type=0,Subdiv=3,
                 RopeMaterial="cable/cable",Width=width,Collide=0)


def impound(m):
    x,y,z = GATE
    def p(u,v,h):
        return x+u,y+v,z+h
    # The container opens down local -Y. Match the sill height and
    # the projecting rear lip rather than centring on its physics hull.
    m.prop("props_wasteland/cargo_container01b",p(267,0,60.34),-90)
    m.prop(path("quarry_throat"),GATE)
    for d in (-1,1):
        m.prop(COMBINE+"combine_barricade_med01a",p(25,d*80,30),180)
        m.prop(COMBINE+"combine_barricade_short01a",p(7,d*32,136),180)

    # Separate optical layers, with the actual collision between them.
    # Disable every layer under one target, including on a return visit.
    def sheet(u,v,mat,solid):
        m.entity("func_brush",p((u+v)/2,0,55),targetname=LOAD,solidity=solid,
                 disableshadows=1,children=[m.brush(p(u,-46,3),p(v,46,107),mat,8)])
    sheet(-1,1,INVISIBLE,0)
    for a,b,texture in ((-3,-2,FIELD),(2,3,FIELD+"2")):
        t = Surface(texture)
        sheet(a,b,sides(west=t,east=t),1)

    # A person behind the shield cannot receive a normal use trace.
    # Talk through it until it drops. Retire the hitbox with the field.
    button(m,"hb_grille",p(-5,0,56),(2,80,53))
    # Escape path clears the tow bar. The far side runs into the same
    # public network that the single-track road runs through.
    for u,v,h in ((327,0,18),(203,0,18),(53,0,18),(-71,0,8),
                  (-103,135,8),(-54,289,8)):
        m.node(*p(u,v,h))

    # The stock Source sound entry really is spelled "sheild".
    m.entity("ambient_generic",p(0,0,57),targetname="hb_hum",message="combine.sheild_loop",
             radius=465,pitchstart=100,pitch=100,health=8,spawnflags=0)
    m.entity("ambient_generic",p(-5,0,48),targetname="hb_contact",message="combine.sheild_touch",
             radius=102,pitchstart=75,pitch=100,health=6,spawnflags=16,spinup=45,
             spindown=45,fadein=8,fadeout=10)
    m.entity("trigger_multiple",p(0,0,54),targetname="hb_touch",spawnflags=1,wait=.2,
             children=[m.brush(p(-8,-45,4),p(8,45,105),"tools/toolstrigger")],
             events=[out("OnStartTouch","hb_contact","PlaySound"),
                     out("OnEndTouch","hb_contact","StopSound")])
    m.entity("logic_relay",p(12,0,92),targetname="hb_release",spawnflags=2,
             events=[out("OnTrigger",k,"Disable") for k in (LOAD,"hb_touch")]+
                    [out("OnTrigger",k,"StopSound") for k in ("hb_contact","hb_hum")]+
                    [out("OnTrigger","hb_grille","Kill")])


def feeder(m):
    m.prop("props_vehicles/generatortrailer01",TRAILER)
    m.prop(path("quarry_mast"),TRAILER,solid=0)
    button(m,GENSET,(12795,-4121,190),(35,9,23))
    # Feed one overhead line to the head, a second armoured drop along
    # the ground to the back of the barrier. No cables across the doorway.
    tether(m,"hb_high_",[(12766,-4133,304),(13138,-3675,379)],14,1.7)
    tether(m,"hb_low_",[(12859,-4173,171),(12925,-4247,139),
                        (13002,-4253,140),(13060,-4251,167)],1,1.41)
    m.entity("prop_thumper",HAMMER,model="models/props_combine/combinethumper002.mdl",
             angles="0 270 0",targetname=DRIVE,EffectRadius=1000,dustscale=128,
             events=[out("OnThumped",key+"_retreat") for key in VERMIN])
    # No template, repeatable spawner or kill volume. Trigger once by
    # hand on a power cut. Both burrows are under the same restrictor.
    for key,at in zip(VERMIN,((13581,-3866,146),(12545,-3921,148))):
        m.entity("npc_antlion",at,model="models/antlion.mdl",targetname=key,
                 startburrowed=1,angles="0 167 0" if at[0]>13000 else "0 5 0",
                 events=[out("OnUnBurrowed",key+"_retreat","Enable")])
        # Retire the two creatures only on a real impact, once they
        # surface. Behind the freight van they can lose sight of the
        # hammer and keep the entire road in combat indefinitely.
        m.entity("logic_relay",(at[0],at[1],at[2]+49),targetname=key+"_retreat",
                 StartDisabled=1,events=[out("OnTrigger",key,"BurrowAway"),
                                         out("OnTrigger","!self","Disable")])

    # Isolation is reached by the existing ladder in the retaining wall.
    # Receiver, exchange and load sheet remain in their original rooms.
    m.prop(path("quarry_spur"),(11800,-2531,667),solid=0)
    m.prop("props_lab/powerbox02a",(11807.27,-2531,667))
    button(m,FUSE,(11814,-2531,667),(5,20,41))
    button(m,BOARD,(12017,-2511,642),(15,20,7))
    button(m,EXCHANGE,house(-119,-89,91),(14,6,23))


def attach(m):
    impound(m)
    feeder(m)
