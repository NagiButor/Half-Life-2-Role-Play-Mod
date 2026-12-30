"""Between Blows. The night shift is counted in beds.

All evidence can be found before speaking. The prisoner, the signatory
and the cook can die independently. The field, the restrictor and the
delivery of the written order are three separate decisions.
"""
from headway import (BOARD, CELL, DRIVE, EXCHANGE, FUSE, GENSET, REFUGE, VERMIN,
                     house)
from story import (BUNK, CONTROL, HANA, LANDING, PORTERS, RESIDENTS, ROAD, SOUP,
                   action, actor, carrying, choice, duty, en, event, fire, flag,
                   give, is_set, journal, line, model, place, reputation, rpgdata,
                   take, task, tokens, trust)

EDA = "c27_eda"
FERENC = "c27_ferenc"
JOB = "c27_blow"
ORDER = "c27_absence"
BACK = (13008, -4170, 145)


def alive(who):
    return action("alive", target=who)


def absent(flag_id):
    return is_set("hb_"+flag_id, False)


def seen(flag_id):
    return is_set("hb_"+flag_id)


def docket(p):
    p.items.append(rpgdata.ItemDef(
        id=ORDER, base="note", category="note", name=en("Night return, Stair C"),
        desc=en("Half a sandwich pressed flat between the leaves. The top sheet is a carbon."),
        text=en("CIVIL PROTECTION     HOUSING DETAIL     27 W\n"
                "Return of unoccupied beds     Stair C\n\n"
                "23   absent three nights     confirmed by F. VARGA\n"
                "Review at the line exchange before reassignment.\n"
                "Witness allowance   one adjoining berth\nCircuit register     holding pen 0.6     hammer 8.0\n\n"
                "Below, in pencil\n"
                "They brought her to the tip on Monday. Signed the return Thursday. "
                "How was she meant to sleep at home?\n\n"
                "If this reaches the kitchen, keep twenty-three on the book. "
                "Leave the cup on the hook."),
        model="models/props_c17/paper01.mdl", weight=0., value=0, quest=True))
    q = model.Quest(JOB)
    q.title = en("Between Blows")
    q.desc = en("A housing detail counts a worker missing on the very nights it holds her at the quarry.")
    s = model.Stage()
    s.title = en("The empty bed")
    s.desc = en("From the cottage turn right on the paved road. Take the cart track east to the belt. Climb the ladder.")
    s.objectives = [
        task("read", "Find the night return in the glass booth above the quarry road.",
             "cond", BOARD, checks=[seen("copy")]),
        task("out", "Get Eda clear of the field alive.", "cond", optional=True, checks=[seen("safe")]),
        task("hear", "Hear the lineman's account at the cottage west of the junction.",
             "cond", FERENC, optional=True, checks=[seen("heard")]),
        task("send", "Deliver the return to the canteen on Stair C or certify the vacancy at the cottage.",
             "cond", checks=[seen("done")]),
    ]
    s.final = True
    q.stages = [s]
    q.xp = 22
    p.quests.append(q)

    # The actors may be dead, hostile or unknown. Nothing here depends
    # on a particular greeting, nor does using the switch grant the order.
    event(p,"hb_start","when",flag("hb_open"),action("quest_start",quest=JOB),
          needs=[seen("lead")])
    event(p,"hb_read","use",journal("The carbon is in your notes."),where=ROAD,
          target=BOARD,needs=[seen("copy"),absent("done")],once=False)
    event(p,"hb_copy","use",flag("hb_lead"),flag("hb_copy"),give(ORDER),
          journal("Bed 23. Three nights away while held here. Take the return to Stair C or the line exchange."),
          where=ROAD,target=BOARD,needs=[absent("copy")])


def current(p):
    # The two selectors are mutually exclusive. The noisy option is always
    # possible. Restore the hammer from its trailer, never the cell.
    sealed, clear = absent("free"), seen("free")
    open_gate = [flag("hb_lead"),flag("hb_free"),fire("hb_release","Trigger")]
    event(p,"hb_reset","confirm_use",flag("hb_restart"),fire(DRIVE,"Enable"),
          journal("The hammer is coming back up. The field stays off."),where=ROAD,
          target=GENSET,needs=[seen("blackout"),absent("restart")],
          prompt="Restart the restrictor with the cell disconnected?")
    event(p,"hb_split","use",journal("Restrictor running. The cell is isolated."),
          where=ROAD,target=GENSET,needs=[clear,absent("blackout")],once=False)
    event(p,"hb_off","confirm_use",*open_gate,flag("hb_blackout"),fire(DRIVE,"Disable"),
          fire(VERMIN[0],"Unburrow",delay=1.7),fire(VERMIN[1],"Unburrow",delay=3.4),
          journal("The ground is moving. Restart the hammer at the trailer."),
          where=ROAD,target=GENSET,needs=[sealed],
          prompt="Cut power to the cell AND the antlion restrictor?")
    event(p,"hb_free_back","map_enter",fire("hb_release","Trigger"),where=ROAD,
          needs=[clear],once=False)
    event(p,"hb_motor_back","map_enter",fire(DRIVE,"Disable"),where=ROAD,
          needs=[seen("blackout"),absent("restart")],once=False)
    for index,bug in enumerate(VERMIN):
        down = "lost_"+str(index)
        event(p,"hb_"+down,"kill",flag("hb_"+down),target=bug,where=ROAD)
        event(p,"hb_bury_"+str(index),"map_enter",fire(bug,"Kill"),where=ROAD,
              needs=[seen(down)],once=False)
        event(p,"hb_surface_"+str(index),"map_enter",fire(bug,"Unburrow",delay=1.2+index),
              where=ROAD,needs=[seen("blackout"),absent("restart"),absent(down)],once=False)

    event(p,"hb_alone","use",journal("The holding pen is already offline."),
          where=ROAD,target=FUSE,needs=[clear],once=False)
    # Higher priority solutions suppress the lower ones. Each press can
    # post exactly one confirmation, including with a skilled character.
    skill = action("skill",name="repair",op=">=",value=35)
    reason = action("stat",name="int",op=">=",value=7)
    novice = {**skill,"op":"<"}
    mystery = [{**reason,"op":"<","or":True},absent("copy")]
    for tag,checks,caption in (
            ("code",[seen("code")],"Follow Varga's instructions and isolate the lower pair?"),
            ("fix",[absent("code"),skill],"[Repair 35] Bridge the restrictor and cut the field?"),
            ("deduce",[absent("code"),novice,seen("copy"),reason],
             "[Intelligence 7] Match the night meter to the idle circuit?")):
        event(p,"hb_"+tag+"_cut","confirm_use",*open_gate,flag("hb_"+tag+"_cut"),
              journal("The hammer keeps beating. The way out of the container is open."),
              where=ROAD,target=FUSE,needs=[sealed,*checks],prompt=caption)
    event(p,"hb_unknown","use",flag("hb_lead"),
          journal("Two live circuits. Find Varga west of the junction, or cut both at the trailer."),
          where=ROAD,target=FUSE,needs=[sealed,absent("code"),novice,*mystery],once=False)


def captive(p):
    # Opening a switch is not a rescue. Confirm the crossing on the
    # actor's hull, even if the player is up in the screen house.
    live = [seen("free"),alive(EDA),absent("dead")]
    for rid,name,point,size,opened in (
            (53,"sill",BACK,[101,86,132],[]),
            (54,"safe",REFUGE,[118,121,140],[seen("sill")])):
        zone = "hb_at_"+name
        place(p,ROAD,rid,"zone",point,name=zone,size=size)
        event(p,"hb_step_"+name,"when",flag("hb_"+name),where=ROAD,
              needs=[*live,*opened,action("npc_zone",name=zone,target=EDA,at_post=.22)])
    event(p,"hb_steps","when",trust(EDA,12),reputation(PORTERS,1),
          journal("Eda made it to the track by the restrictor."),where=ROAD,
          needs=[*live,seen("safe")])
    event(p,"hb_talk","use",action("dialog",target=EDA),where=ROAD,target="hb_grille",
          needs=[alive(EDA),absent("free")],once=False)
    event(p,"hb_dead","kill",flag("hb_dead"),fire("hb_grille","Kill"),where=ROAD,target=EDA)
    event(p,"hb_lost_back","map_enter",fire("hb_grille","Kill"),where=ROAD,
          needs=[seen("dead"),absent("free")],once=False)
    event(p,"hb_fell","when",journal("Eda died. The signed return is still evidence."),
          needs=[seen("lead"),seen("dead"),absent("safe"),absent("done")])
    approach = duty("hb_out","Clear the screen",at=BACK,yaw=180,needs=[seen("free")])
    approach.run = True
    shelter = duty("hb_road","Reach the track",at=REFUGE,yaw=123,needs=[seen("sill")])
    shelter.run = True
    actor(p,EDA,"Eda",PORTERS,"humans/group02/female_03",
          [(ROAD,52,CELL,180,[absent("dead")])],
          [shelter, approach,duty("hb_wait","Listen for the engine",at=CELL,yaw=180)],[
              line(0,"Wait for the hammer. [short pause] They can hear you in there.",
                   choice("Who put you in here?",10,apply=[flag("hb_lead")]),
                   choice("I'll have a look around.")),
              line(10,"Two of them. Asked me to sign for my bedding. They'd folded it before they came to get me.",
                   choice("How do I get you out?",11),choice("I'll be back.")),
              line(11,"Little box by the door. Up the ladder. [short pause] Don't touch the trailer unless you can shoot."),
              line(12,"Out of the way, please. I can make it.",greeting=[seen("free"),absent("safe")]),
              line(21,"It's quiet. [short pause] Too quiet. Can you get that thing running again?",
                   choice("Where's the switch?",22),choice("I'll have a look."),
                   greeting=[seen("safe"),seen("blackout"),absent("restart"),absent("done")]),
              line(22,"Same one on the trailer. Don't worry about me. It can't close the gate from here."),
              line(13,"Look at my hands. [short pause] Every time it hits the ground, they start up again.",
                   choice("There's a return for bed twenty-three.",14,
                          needs=[seen("copy"),absent("done")]),
                   choice("Did they take your papers?",15,needs=[absent("copy")]),
                   choice("Which way back to town?",16),
                   choice("Get some rest."),greeting=[seen("safe"),absent("done"),
                          {**absent("blackout"),"or":True},seen("restart")]),
              line(14,"Twenty-three's mine. Hana keeps the roll behind the soup pot. Give it to her before they collect it.",
                   choice("I will."),choice("I'll see what Varga says.")),
              line(15,"Up there in the glass house. I saw one of them climbing down with my lunch in his hand."),
              line(16,"Follow the ruts until you reach the paved road. Turn right, then left by the meadow. That'll take you to the gasworks."),
              line(17,"Hana's kept me on the roll? [short pause] Good. I can go back when they change the watch.",
                   choice("What will you do until then?",18,needs=[absent("thanks")],
                          apply=[flag("hb_thanks"),give("rpm_water")]),
                   choice("Keep your head down."),greeting=[seen("safe"),seen("appeal")]),
              line(18,"Count the blows. See how far I get. Here, it's the clean one."),
              line(19,"They read my number out on the line. Somebody signed the return. Go on, leave me be.",
                   greeting=[seen("safe"),seen("certified")]),
              line(20,"Six one seven. [short pause] That was your bed. Where are you going to sleep?",
                   greeting=[seen("safe"),seen("swap")]),
          ],"Still here.")


def hand_in():
    return [seen("copy"),absent("done"),carrying(ORDER)]


def filed(outcome):
    return [flag("hb_done"),flag("hb_"+outcome),take(ORDER)]


def canteen():
    # Existing service remains available. The replacement ration is
    # issued once, only if the former occupant got out and is still alive.
    return [
        choice("[Show night return] They had her locked up for all three nights.",50,
               needs=hand_in()),
        choice("Any news of bed twenty-three?",53,
               needs=[seen("certified"),absent("quiet")],apply=[flag("hb_quiet")]),
        choice("Did Varga's wife get her tag?",54,
               needs=[seen("swap"),absent("quiet")],apply=[flag("hb_quiet")]),
    ]


# RPMConduct makes a civilian flee at trust <= -25. Either rebuke on
# its own closes trade but leaves the refusal audible. Follow a threat
# with exposure and the two penalties add up to flight.
def kitchen_lines():
    done = [*filed("appeal"),reputation(RESIDENTS,3),trust(HANA,12),
            trust(FERENC,-18),reputation(CONTROL,-1)]
    return [
        line(50,"I knew it. Look there. Monday, soup tin full to the rim. Tuesday the same. Let me pin that up.",
             choice("[Post the return] Keep her on the roll.",51,
                    needs=[*hand_in(),seen("safe"),absent("dead")],
                    apply=[*done,give(SOUP),give("rpm_ration"),trust(EDA,12)]),
             choice("[Post the return] Let the whole stair see who signed it.",52,
                    needs=[*hand_in(),{**absent("safe"),"or":True},seen("dead")],apply=done),
             choice("I still need it.")),
        line(51,"Here's her supper. You have the other one. Go on, before I change my mind."),
        line(52,"I'll put it right under the prices. There's a man comes here every day to read those."),
        line(53,"New name, same cup. She had a little flower on the side. I've put it away."),
        line(54,"She stitched it inside her coat. Made me check it twice on the stairs."),
    ]


def lineman(p):
    # What the player gives up on the third route is an actual unredeemed
    # station assignment. The waterworks way into Stair C remains possible.
    for when in ("when","map_enter"):
        event(p,"hb_notice_"+when,when,fire("ls_return23","Enable"),where=LANDING,
              needs=[seen("appeal")],once=when=="when")
    event(p,"hb_clerk","kill",flag("hb_no_clerk"),target=FERENC,where=ROAD)
    event(p,"hb_return_sent","use",journal("The return has already gone in."),where=ROAD,
          target=EXCHANGE,needs=[seen("done")],once=False)
    # The filing is still possible if she died on the way out. A false
    # return then conceals a death. Never spend a bunk to save hers.
    claim = [*filed("certified"),trust(FERENC,20),reputation(CONTROL,2),reputation(RESIDENTS,-2)]
    event(p,"hb_invoice","confirm_use",*claim,trust(EDA,-20),
          journal("Bed 23 struck from the list. The witness allowance is approved."),
          where=ROAD,target=EXCHANGE,needs=[*hand_in(),absent("dead")],
          prompt="Confirm three nights absent? Eda will lose her bed.")
    event(p,"hb_omit","confirm_use",*claim,
          journal("Bed 23 struck from the list. The night return says nothing about Eda's death."),
          where=ROAD,target=EXCHANGE,needs=[*hand_in(),seen("dead")],
          prompt="File Eda as absent? Her death will stay off the record.")
    event(p,"hb_exchange","use",flag("hb_lead"),
          journal("Night returns. The matching circuit number is on the load sheet above the quarry."),
          where=ROAD,target=EXCHANGE,needs=[absent("copy")],once=False)
    off = house(-158,13,28)
    chair = house(158,18,28)
    rest = duty("hb_stove","Wait by the stove",at=chair,yaw=-140)
    rest.start,rest.duration = 22.,8.
    alarm = duty("hb_hide","Stay away from the exchange",at=chair,yaw=170,
                 needs=[{**seen("appeal"),"or":True},seen("threat")])

    def available():
        return [absent("appeal"),absent("threat"),absent("no_clerk")]
    def trade():
        o = choice("[Trade] Have you got anything to spare?",needs=available())
        o.trade = True
        return o
    def hear():
        return choice("Who gets the empty bed?",12,needs=[seen("lead"),absent("done")],
                      apply=[flag("hb_lead"),flag("hb_heard")])
    def advice():
        return choice("How do I disconnect the field?",11,
                      needs=[seen("lead"),absent("dead"),absent("free"),absent("code")],apply=[flag("hb_lead")])
    def offer():
        return choice("[Surrender bed 617] Take mine. Call off the claim.",17,
                      needs=[*hand_in(),seen("heard"),absent("dead"),carrying(BUNK),is_set("ls_key",False)],
                      apply=[*filed("swap"),take(BUNK),flag("hb_code"),trust(FERENC,30),
                             trust(EDA,20),reputation(RESIDENTS,2)])
    def credit():
        return choice("I confirmed the vacancy. Where's my cut?",18,
                      needs=[seen("certified"),absent("paid"),absent("threat")],
                      apply=[flag("hb_paid"),action("money",value=9)])
    work = [absent("free"),absent("dead"),absent("code")]
    n = actor(p,FERENC,"Ferenc Varga",RESIDENTS,"humans/group01/male_05",
          [(ROAD,51,off,-64,[absent("no_clerk")])],
          [alarm,rest,duty("hb_counter","Mind the exchange",at=off,yaw=-64)],[
              line(0,"Mind the wire. I get one spare a year.",
                   choice("What are you listening for?",10,
                          needs=[absent("done"),absent("free"),absent("dead")],apply=[flag("hb_lead")]),
                   hear(),advice(),offer(),credit(),trade(),choice("I won't keep you.")),
              line(10,"That tick on the line. Quarry hammer. They've got a woman locked up beside it. Something about a bunk.",
                   choice("How do I get there?",21),hear(),advice(),choice("Thanks.")),
              line(11,"You think I want the whole place crawling? I signed for that box.",
                   choice("[Speech 35] Keep the hammer on. Nobody has to know.",13,
                          needs=[*work,action("skill",name="speech",op=">=",value=35)],
                          apply=[flag("hb_code"),trust(FERENC,6)]),
                   choice("[6 tokens] For the spare wire.",14,needs=[*work,tokens(6)],
                          apply=[flag("hb_code"),action("money",value=-6)]),
                   choice("[Strength 6] Tell me or I'll pull your board off the wall.",15,
                          needs=[*work,action("stat",name="str",op=">=",value=6)],
                          apply=[flag("hb_code"),flag("hb_threat"),trust(FERENC,-21)]),
                   hear(),choice("I'll work it out.")),
              line(12,"My wife. [short pause] We got separated at the depot. They said if I found an empty bed on my stair they'd put her in it.",
                   choice("So you sent them after Eda?",16),offer(),advice(),choice("I see.")),
              line(13,"Leave the red pair connected. Pull the lower two together. Box on your left as you go in."),
              line(14,"Lower pair. In the little box by the door. [short pause] I didn't sell you that."),
              line(15,"All right! The bottom two. Pull them both. Now get out."),
              line(16,"She was in that box already. All I did was tell them she hadn't slept at home.",
                   offer(),advice(),choice("That's all I wanted to know.")),
              line(17,"Six one seven. Let me write that down. [short pause] I'll send the correction. It's the lower pair in the box."),
              line(18,"She'll be in on the late train. Here. All I've got till next week."),
              line(19,"My name on the canteen wall. Can't even go in there for water now.",
                   greeting=[seen("appeal")]),
              line(20,"I told you what you wanted. Leave me alone.",greeting=[seen("threat"),absent("appeal")]),
              line(21,"Turn right when you hit the tarmac. Then left, where the wheel marks go through the grass. Follow the belt."),
          ],"Keep it down.")
    n.actor.vendor = dict(list="rpm_water:3;item_healthvial:1;bobby_pin:2",money=12,
                          markup=1.38,pays=.55,restock_hours=48,currency="rpm_credits",
                          conditions=available())


def between_blows(p):
    docket(p)
    current(p)
    captive(p)
    lineman(p)
