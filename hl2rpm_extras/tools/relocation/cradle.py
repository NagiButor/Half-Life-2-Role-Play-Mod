"""Stock station telephone. All coordinates follow the supplied VVD.

The hook and the loose bakelite receiver use the same origin as the
cabinet. Roll about a point behind the hook so both ends of the
receiver come clear, the earpiece rises and the mouthpiece comes forward.
Only the cabinet collides. The cord moves with the lower end of the grip.
"""
from architecture import out

HANDSET = "props_trainstation/payphone_reciever001a"
MOTION = "rpm_motion:momentary"
STROKE = 22
SPEED = 78
DEAD = 1.16
CALL = 8.15
WARNING = 3.4
# public/rope_shared.h subtracts 100 HU before looking up the spring
# length. Allow a loop below the tray even at the far stop of the swivel.
CORD_SLACK = 100 + 27


def receiver(m, at, yaw, name, button, *, taps=False):
    if yaw not in (90,270):
        raise ValueError("orient the swivel about the instrument's horizontal axis")
    face = 1 if yaw == 90 else -1
    x,y,z = at
    def point(side,front,h):
        return (x+face*side, y+face*front, z+h)
    lift = name+"_lift"
    px,py,pz = point(0,-7.5,38.75)
    pivot = m.brush((px-1,py-1,pz-1),(px+1,py+1,pz+1),"tools/toolsinvisible")
    # Non-solid, one-way, commanded return, roll, no NPC use, silent.
    flags = 8|16|32|64|512|4096
    if face < 0:
        flags |= 2
    m.entity("func_door_rotating",(px,py,pz),targetname=lift,children=[pivot],
             speed=SPEED,distance=STROKE,wait=-1,dmg=0,spawnflags=flags,
             ResponseContext=MOTION,
             disableshadows=1,disableshadowdepth=1,
             events=[out("OnOpen",button,"AddOutput","spawnflags 1"),
                     out("OnOpen",name+"_click","PlaySound"),
                     out("OnFullyClosed",name+"_rest","PlaySound"),
                     out("OnFullyClosed",button,"AddOutput","spawnflags 1025")])
    m.prop(HANDSET,at,yaw,kind="dynamic_override",name=name,solid=0,parentname=lift,
           DisableBoneFollowers=1,disableshadows=1,ResponseContext=MOTION)
    # Fixed lead exits the near side of the coin tray, below its lip.
    # The other end uses the stock receiver's off-centre cord socket.
    m.entity("move_rope",point(5.62,11.13,-.82),targetname=name+"_lead",
             NextKey=name+"_plug",Slack=CORD_SLACK,Type=0,Subdiv=3,NoWind=1,ResponseContext=MOTION,
             Width=.38,TextureScale=1,RopeMaterial="cable/cable",Collide=0)
    m.entity("keyframe_rope",point(-.83,8.83,9.32),targetname=name+"_plug",
             parentname=lift,Type=0,NoWind=1,ResponseContext=MOTION,Width=.38,RopeMaterial="cable/cable")
    # The line itself has a recorded contact bounce. Keep the physical
    # sounds at the cradle quiet enough to hear it and the caller.
    def sound(label,wav,level):
        m.entity("ambient_generic",point(0,13,15),targetname=name+"_"+label,
                 message=wav,radius=126,health=level,spawnflags=48)
    sound("click","buttons/button17.wav",4)
    sound("rest","physics/plastic/plastic_box_impact_soft1.wav",6)
    if taps:
        sound("tap","physics/plastic/plastic_box_impact_soft4.wav",5)


def raise_handset(name, seconds):
    from story import fire
    return (fire(name+"_lift","Open"),fire(name+"_lift","Close",delay=seconds))


def put_back(name, button):
    # Entering a map after a load recreates entities at rest.
    # An interrupted call has no remaining sound or delayed button input.
    from story import fire
    return (fire(name+"_lift","Close"),fire(button,"AddOutput","spawnflags 1025"))
