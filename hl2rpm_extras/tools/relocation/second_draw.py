"""One per Address. The discrepancy is on the bath house seal.

There is one discretionary fill at the cart. The public standpipe, the
supervisor's signature and the porter on Stair C remain independent.
"""
from story import (BUNK, CONTROL, LANDING, NINE, OSKAR, RESIDENTS, action, actor, carrying,
                   choice, duty, en, event, fire, flag, give, is_set, journal, line,
                   model, place, reputation, rpgdata, take, task, tokens, trust)

LAJOS, METER = "c27_lajos", "c27_meter"
JOB = "c27_draw"
EMPTY = "c27_empty"
WATER = "rpm_water"
TAIL = (-99,827,-43)
HATCH = (-496,880,-43)
SEAL = (-766,1184,-38)
BRIDGE = (356,622,-43)
DOOR = (-663,-1229,-43)


def yes(k):
    return is_set("ld_"+k)


def no(k):
    return is_set("ld_"+k,False)


def mark(k):
    return flag("ld_"+k)


def alive(who):
    return action("alive",target=who)


def dead(who):
    return {**alive(who),"not":True}


def district(p):
    p.items.append(rpgdata.ItemDef(
        id=EMPTY,base="generic",category="misc",name=en("Empty water bottle"),
        desc=en("A screw cap on a piece of string. Refill it at a working street tap."),
        model="models/props_junk/garbage_plasticbottle001a.mdl",
        weight=.04,value=0,stackable=True))
    # Both events can be evaluated on the same press. Refill must precede
    # the one original bottle left at the post; never mint a second one.
    event(p,"n9_refill","use",take(EMPTY),give(WATER),
          journal("Refilled one bottle."),where=NINE,target="n9_tap",once=False,
          needs=[is_set("pw_house"),is_set("n9_drink"),carrying(EMPTY)])
    q = model.Quest(JOB)
    q.title = en("One per Address")
    q.desc = en("The water cart serves registered addresses. Stair C has more mouths than beds.")
    s = model.Stage()
    s.title = en("A second draw")
    s.desc = en("Try the bath house seal, ask the unit at the cart or find water elsewhere. "
                "The pump house can feed the other bank.")
    s.objectives = [
        task("seal","Read the requisition seal on the old bath doors.","cond","n9_seal",
             optional=True,checks=[yes("seal")]),
        task("decide","Get water to Lajos or report the unregistered tenants to Civil Protection.",
             "cond",LAJOS,checks=[yes("done")]),
    ]
    s.final = True
    q.stages = [s]
    q.xp = 15
    p.quests.append(q)
    # Leave the jar at the occupied threshold while entering the building.
    # A later visit to the street must not leave a second jar on his hand.
    event(p,"ld_lift","map_enter",fire("n9_grip","Trigger"),where=NINE,
          needs=[alive(LAJOS),no("setdown")],once=False)
    event(p,"ld_sill","map_leave",mark("setdown"),where=NINE,target=LANDING,
          needs=[yes("delivered"),no("riser")])
    event(p,"ld_left","map_enter",fire("n9_jar","Disable"),where=NINE,
          needs=[yes("setdown")],once=False)
    event(p,"ld_drop","kill",fire("n9_jar","Kill"),where=NINE,target=LAJOS)
    event(p,"ld_still","map_enter",fire("ls_dutyjar","Enable"),where=LANDING,
          needs=[yes("setdown")],once=False)
    event(p,"ld_begin","when",mark("opened"),action("quest_start",quest=JOB),needs=[yes("asked")])
    event(p,"ld_loss","when",mark("lost"),action("quest_fail",quest=JOB),
          journal("Lajos died. There is no one to carry the jar. Check the public tap across the bridge."),
          needs=[yes("opened"),dead(LAJOS),no("done")])
    event(p,"ld_number","use",mark("seal"),
          journal("Baths 36. Occupied by Civil Protection. Water account still open."),
          where=NINE,target="n9_seal",once=False)
    # A night inspection opens a short opportunity at the other end
    # of the yard. Require the unit to physically reach the padlock.
    for rid,key,xyz,extent in ((21,"seal",SEAL,[111,92,138]),(22,"stair",DOOR,[147,126,145]),
                                (23,"bridge",BRIDGE,[122,127,135])):
        place(p,NINE,rid,"zone",xyz,name="ld_at_"+key,size=extent)
    event(p,"ld_upstairs","when",mark("delivered"),trust(OSKAR,7),where=NINE,
          needs=[yes("shared"),alive(LAJOS),action("npc_zone",name="ld_at_stair",target=LAJOS,at_post=.24)])
    event(p,"ld_spilt","when",journal("Lajos never reached Stair C."),where=NINE,
          needs=[yes("shared"),no("delivered"),dead(LAJOS)])
    event(p,"ld_line","map_enter",fire("ls_line","Disable"),fire("ls_return","Enable"),
          fire("ls_dry","Disable"),fire("ls_indoors","Enable"),
          where=LANDING,needs=[yes("watch")],once=False)
    event(p,"ld_cordon","when",mark("watch"),trust(OSKAR,-17),where=NINE,
          needs=[yes("filed"),alive(METER),action("npc_zone",name="ld_at_bridge",target=METER,at_post=.24)])


def cart(p):
    def dispense():
        return [mark("drawn"),give(WATER),fire("n9_pour","Trigger")]
    # Feedback first. Later events observe earlier actions on this input.
    fresh = [no("drawn")]
    stealth = [alive(METER),no("permit"),*fresh,
               action("npc_zone",name="ld_at_seal",target=METER,at_post=.24)]
    event(p,"ld_empty","use",journal("The cart has already issued its last measure."),where=NINE,
          target="n9_cart",needs=[yes("drawn")],once=False)
    event(p,"ld_guard","use",journal("The unit by the cart wants a registered address."),
          where=NINE,target="n9_cart",needs=[*fresh,no("permit"),alive(METER),
          action("npc_zone",name="ld_at_seal",target=METER,at_post=.24,**{"not":True})],once=False)
    event(p,"ld_hear","use",journal("The unit is listening. Sneak 30 to open the valve quietly."),
          where=NINE,target="n9_cart",needs=[*stealth,action("skill",name="sneak",op="<",value=30)],once=False)
    event(p,"ld_quiet","use",mark("quiet"),*dispense(),journal("One bottle under cover of the inspection."),
          where=NINE,target="n9_cart",needs=[*stealth,action("skill",name="sneak",op=">=",value=30)])
    event(p,"ld_clear","use",*dispense(),where=NINE,target="n9_cart",needs=[*fresh,yes("permit")])
    event(p,"ld_unwatched","use",*dispense(),where=NINE,target="n9_cart",
          needs=[*fresh,no("permit"),dead(METER)])


def attendant(p):
    pending = [no("done")]
    def share():
        return [mark("asked"),mark("done"),mark("shared"),trust(LAJOS,22),
                reputation(RESIDENTS,2)]
    def jar():
        return [choice("[Pour your water into the jar] Here, hold it still.",node,
                       needs=[*pending,carrying(WATER),check],
                       apply=[take(WATER),give(EMPTY),*share()])
                for node,check in ((12,alive(OSKAR)),(23,dead(OSKAR)))]
    def main():
        return choice("Stop queuing. The tap across the bridge is running.",13,
                      needs=[*pending,is_set("pw_house")],apply=[*share(),mark("riser")])
    def directions():
        return choice("How do I get a second one?",11,
                      needs=[*pending,no("drawn"),no("permit"),alive(METER)],apply=[mark("asked")])
    actor(p,LAJOS,"Lajos",RESIDENTS,"humans/group01/male_06",
          [(NINE,11,TAIL,152,[])],[
              duty("ld_carry","Take the jar to Stair C",at=DOOR,yaw=-40,needs=[yes("shared")]),
              duty("ld_avoid","Keep away from the bridge",at=(-373,1170,-38),yaw=-124,
                   needs=[yes("filed")]),
              duty("ld_wait","Queue at the cart",at=TAIL,yaw=152)],[
              line(0,"Thirty-six showers in there. [short pause] Now I carry water across the bridge in a jam jar.",
                   choice("Who's it for?",10,needs=[no("done")],apply=[mark("heard")]),
                   *jar(),main(),choice("Excuse me.")),
              line(10,"Two women sleeping in the drying room on Stair C. One on nights, one on days. [short pause] One coat between them.",
                   *jar(),main(),directions(),
                   choice("I'll get water to the landing.",14,apply=[mark("asked")]),
                   choice("I'm staying out of it.")),
              line(11,"He counts doors. Not people. Used to come round at two in the morning and try the lock on the baths.",
                   choice("What if I fix the pump?",14,needs=[is_set("pw_set",False)]),
                   choice("Somebody's coming.")),
              line(12,"Steady. [short pause] Good. Keep the bottle. I'll put in a word with the porter."),
              line(13,"The blue one? [short pause] That's mine. I put that in. You should see what comes out the first minute."),
              line(14,"Get it up to the first landing and I'll do the rest."),
              line(15,"Keep it down. Nobody on that side of the canal is supposed to know.",
                   *jar(),main(),directions(),
                   choice("The unit's gone. Try the cart.",16,needs=[dead(METER),no("drawn")]),
                   choice("I'll be back."),greeting=[yes("asked"),no("done")]),
              line(16,"I get caught with that seal broken, they'll be asking who it's for. You open it."),
              line(17,"Mind the lid. It doesn't fit.",greeting=[yes("shared"),no("setdown"),no("riser")]),
              line(18,"Both of them asleep when I got here. [short pause] I left it between the shoes.",
                   greeting=[yes("setdown")]),
              line(19,"Go on, walk across. [short pause] Let's see if they ask you for your papers.",
                   greeting=[yes("filed"),alive(METER)]),
              line(20,"It was a mistake telling you where they sleep.",
                   greeting=[yes("filed"),dead(METER)]),
              line(21,"They'll hear the pipes long before I get there.",
                   greeting=[yes("riser"),no("delivered")]),
              line(22,"She came down in her socks to see if it was true.",greeting=[yes("riser"),yes("delivered")]),
              line(23,"Go slow. There. Keep the bottle. [short pause] I'll let myself in round the back."),
          ],"Easy with that.")


def watchman(p):
    # Guard the wash-house seal during the two o'clock check. Never rely
    # on the clock alone to decide whether an unattended tap is safe.
    check = duty("ld_count","Inspect the requisition seal",at=SEAL,yaw=92)
    check.start,check.duration = 2.,1.
    pending = [yes("heard"),no("done"),alive(LAJOS)]
    account = [no("drawn"),no("permit"),no("filed")]
    def report():
        return choice("About the second container. I know who's drinking it.",20,needs=pending)
    def permit(method):
        return [mark("permit"),mark(method)]
    actor(p,METER,"Civil Protection",CONTROL,"police",
          [(NINE,12,HATCH,-16,[])],[
              duty("ld_patrol","Check crossings to the landing",at=BRIDGE,yaw=-75,needs=[yes("filed")]),
              check,duty("ld_counting","Check water tags",at=HATCH,yaw=-16)],[
              line(0,"One container per address. [short pause] Show me the back of your tag.",
                   choice("Why are you turning people away?",10,needs=account),
                   choice("[Intelligence 6] The baths are occupied. Charge it to the guard detail.",11,
                          needs=[*account,yes("seal"),action("stat",name="int",op=">=",value=6)],
                          apply=permit("audit")),
                   choice("[Speech 35] Write it down as a leak. I'll take the leaky one.",12,
                          needs=[*account,action("skill",name="speech",op=">=",value=35)],
                          apply=permit("leak")),
                   choice("[Civil Protection] I gave you a name. You owe me.",13,
                          needs=[*account,action("rep",faction=CONTROL,op=">=",value=3)],
                          apply=permit("favor")),
                   report(),choice("Never mind.")),
              line(10,"Stair C drew at six. Any more than that, I need a second address.",
                   choice("[3 tokens] I'm sure you can find one.",14,needs=[*account,tokens(3)],
                          apply=[action("money",value=-3),*permit("paid")]),
                   report(),choice("Then I'll find you an address.")),
              line(11,"Thirty-six. [short pause] Facilities. One unit. Open the tap."),
              line(12,"Defective cap. [short pause] Dispose of it. Go ahead."),
              line(13,"Your assistance is noted. One fill, at the cart."),
              line(14,"Leave those on the ledge. Help yourself."),
              line(15,"At the back of the trailer. Turn the little blue handle.",
                   report(),choice("Right."),greeting=[yes("permit"),no("drawn"),no("filed")]),
              line(16,"Step away from the vehicle.",report(),choice("Going."),
                   greeting=[yes("drawn"),no("filed")]),
              line(20,"Location. [short pause] Be specific.",
                   choice("[Inform] Two women in the drying room on Stair C. They work alternate shifts.",21,
                          needs=pending,apply=[mark("asked"),mark("filed"),mark("done"),mark("permit"),
                          action("money",value=4),reputation(CONTROL,3),reputation(RESIDENTS,-4),
                          # He goes back to the baths and can confront the
                          # informer. Prior violence still overrides dialogue.
                          trust(LAJOS,-20),trust(METER,10)]),
                   choice("I didn't get a good look at them.")),
              line(21,"Control, log a housing violation at Charlie. [short pause] I'll cover the crossing."),
              line(22,"Use the cart and move on.",greeting=[yes("filed"),no("drawn")]),
              line(23,"Keep moving, citizen.",greeting=[yes("filed"),yes("drawn")]),
          ],"Hold it up.",police=True)


def porter_offer():
    return choice("Lajos said he'd put in a word. Any chance of a bed?",26,
                  needs=[yes("delivered"),no("riser"),is_set("ls_key",False),carrying(BUNK,False)],
                  apply=[flag("ls_key"),mark("bed")])


def second_draw(p):
    district(p)
    cart(p)
    attendant(p)
    watchman(p)
