"""Blue Check. Two scraps, a passenger and a number still drawing a meal.

The woman in the issue line is the same actor who works the press.
Her place, the card and the packet survive interrupted conversations
and journeys. The public register can be used without meeting her.
"""
from dlgedit.sounddata import Bark
from bench_scene import work
from cab_post import POST, REPLY
from issue_shift import PIROSKA, BLOCK, MOUTH, free, living
from rank_garden import CASE_NOTE
from story import (CONTROL, INDUSTRIAL, RESIDENTS, SQUARE, WASH, action, actor, choice, duty, en, event,
                   fire, flag, give, is_set, journal, line, model, place, reputation, task, trust)

JAN = "c27_jan"
CHECK = "c27_blue_check"
WAIT = (-438, -58, -41)
PRESS = (-394, -78, -41)
ACTORS = (JAN, PIROSKA)


def yes(key):
    return is_set("bc_"+key)


def no(key):
    return is_set("bc_"+key, False)


def mark(key):
    return flag("bc_"+key)


def gone(who):
    return {**living(who), "not": True}


def either(*tests):
    return [{**test, "or": True} for test in tests[:-1]]+[tests[-1]]


def unavailable(who):
    return is_set("attacked."+who)


def pending():
    return [no("met"), no("settled"), no("filed"), no("forced"), no("closed")]


def attentive():
    # The handover can finish the quest in the middle of her last line.
    # Keep both people facing each other until it has actually ended.
    return [yes("waiting"),no("parted"),no("filed"),no("forced"),no("settled"),
            living(JAN),living(PIROSKA),free(JAN),free(PIROSKA)]


def remember(p):
    q = model.Quest(CHECK)
    q.title = en("Blue Check")
    q.desc = en("A name on a laundry ticket, a strip of cloth on a suitcase. An arrival from the 7.16 is looking for his mother.")
    q.xp = 12
    stage = model.Stage()
    stage.title,stage.final = en("The old cab rank"),True
    stage.desc = en("People leave messages behind the newspaper stand and on the column by the steps. The shift register is across the tracks.")
    stage.objectives = [
        task("reply","Compare the two handwritten messages.","cond",optional=True,
             checks=[yes("post"),yes("slip")]),
        task("card","Find out who still draws Ilona's meal and decide what to do.","cond",
             checks=[yes("closed")])]
    q.stages = [stage]
    q.outcomes = [(key,en(text)) for key,text in (
        ("bc_bench","Piroska brought the packet to the old cab rank. Jan has a place on the morning shift."),
        ("bc_nights","I kept the number off the register. The night shift will share Ilona's portion."),
        ("bc_answer","I told Jan what happened to his mother. He's going to apply for the vacancy."),
        ("bc_report","I gave the laundry number to Control. The card is cancelled."),
        ("bc_take","I threatened Piroska and took the packet she had just collected."),
        ("bc_missed","The packet never made it to the night collection. Piroska died before the handover."),
        ("bc_lost","Jan and Piroska are dead. No one will collect that letter."))]
    p.quests.append(q)
    # Start before processing a decision. A player can bring evidence
    # directly to the window or learn the name after one actor has died.
    event(p,"bc_begin","when",mark("active"),action("quest_start",quest=CHECK),
          needs=[yes("thread"),no("active"),no("closed")])
    def finish(key,need,*act):
        event(p,"bc_"+key,"when",*act,mark("closed"),
              needs=[yes("active"),no("closed"),need])
    finish("report",yes("filed"),reputation(RESIDENTS,-2))
    finish("take",yes("forced"))
    finish("nights",yes("sent"),trust(PIROSKA,9),reputation(RESIDENTS,1))
    event(p,"bc_missed","when",mark("closed"),action("quest_fail",quest=CHECK),
          needs=[yes("active"),yes("nights"),no("sent"),no("closed"),gone(PIROSKA)])
    finish("answer",yes("answer"),trust(JAN,8))
    finish("bench",yes("met"),trust(JAN,17),trust(PIROSKA,12),reputation(RESIDENTS,2))
    event(p,"bc_lost","when",mark("closed"),action("quest_fail",quest=CHECK),
          journal("No one is left to collect the letter."),
          needs=[yes("active"),*pending(),gone(PIROSKA),gone(JAN)])


def scraps(p):
    for key,ref,text in (
        ("post",POST,"Jan. I kept your mother's place. Cab rank. Mornings.   Piroska"),
        ("slip",REPLY,"Mum, I came on the 7.16. Ask for Jan."),
        ("case",CASE_NOTE,"A strip of blue check, torn straight through the pocket. White laundry thread around the handle.")):
        event(p,"bc_read_"+key,"use",mark(key),mark("thread"),journal(text),
              where=SQUARE,target=ref,once=False)
    event(p,"bc_watched","when",mark("window"),where=SQUARE,
          needs=[is_set("ir_lodger_served"),is_set("ir_lodger",False),
                 action("npc_zone",target=PIROSKA,name=MOUTH),action("near",target=PIROSKA,value=162)])


def register(entry):
    # The exclusion roll is public. Reading it, not merely previewing
    # the menu, supplies a second source for the date. Filing remains
    # possible if the claimant or the courier dies, but not after both.
    alive = either(living(PIROSKA),living(JAN))
    verify = [*pending(),*alive,*either(yes("post"),yes("name"),yes("truth"))]
    sheet = ("DISTRICT LAUNDRY   /   PRESS 4\n\nFARKAS, I.   27-441\n"
             "DECEASED     14 FEB\nBED   REASSIGNED\nISSUE   ACTIVE\n"
             "COLLECTOR   LAKATOS, P.\n\nNo substitution recorded. Refer discrepancies to Control.")
    # Keep the key on screen through the first-read action. The open
    # document looks itself up again after the menu refreshes.
    entry("13","Press 4  /  check the vacancy",needs=verify,document=sheet,
          actions=[mark("ledger"),mark("thread")])
    entry("14","Press 4  /  temporary cover",needs=[yes("met"),living(JAN)],
          document="MORNING LIST   /   PRESS 4\n\nFARKAS, J.    PROVISIONAL\n"
                   "INTRODUCED BY   LAKATOS, P.\n\nReport to the loading bay. No bed allocation.")
    # The terminal rebuilds its list synchronously, before the next
    # world tick. Apply Control's ruling in time for the ration check.
    entry("15","Report Lakatos and cancel card 27-441",needs=[*verify,yes("ledger"),
          action("rep",faction=CONTROL,op=">",value=-10)],
          actions=[mark("filed"),trust(PIROSKA,-16),reputation(CONTROL,2)],
          result="Card cancelled. Supplement subject to clearance.")
    entry("16","Press 4  /  issue cancelled",needs=[yes("filed")],
          document="27-441   WITHHELD\n\nCollector to present her own papers for inspection.")


def passenger(p):
    invite=[*pending(),no("waiting"),living(PIROSKA),free(PIROSKA),free(JAN)]
    news=[*pending(),no("waiting"),*either(yes("truth"),yes("ledger"))]
    keep=[*pending(),no("waiting"),living(PIROSKA),free(PIROSKA),yes("truth")]
    return actor(p,JAN,"Jan Farkas",RESIDENTS,"humans/group01/male_08",
        [(SQUARE,85,(-438,-58,-38),52,[])],
        [duty("bc_wait","Mind the checked bag",at=WAIT,yaw=-24,
              needs=attentive()),
         duty("bc_books","Take the morning list to the loading bay",at=(531,384,-41),yaw=37,
              needs=[*either(yes("met"),yes("answer")),action("time",**{"from":6.,"to":15.})]),
         work("bc_board","Look for a new note",(-402,-471,-41),66,11.,1.5),
         work("bc_paper","Wait by the newsagent",(-471,-153,-41),-45,16.,2.),
         duty("bc_rail","Watch the station steps from the old rank",at=WAIT,yaw=49)],
        [line(0,"The blue cloth? [short pause] Mum sent it in her last letter. So she'd know which one was me.",
              choice("Who should I ask for?",10,needs=[no("spoke")]),
              choice("Ilona died in February.",11,needs=news),
              choice("Piroska is looking for you.",13,needs=[*invite,yes("post")]),
              choice("Piroska is dead.",24,needs=[gone(PIROSKA),no("closed"),no("told")],
                     apply=[mark("told")]),
              choice("They cancelled your mother's card.",20,needs=[yes("filed")],apply=[mark("notified")]),
              choice("I'll let you know."),
              apply=[mark("thread"),mark("case")]),
         line(10,"Ilona Farkas. She works at the laundry. I put a note up round the back of the paper stand.",
              apply=[mark("name"),mark("spoke")]),
         line(11,"She can't be dead. [short pause] I got that letter last week.",
              choice("When did she send it?",12),
              choice("Look at the postmark. I'll be back.")),
         line(12,"February. [short pause] The date's on the back of the envelope. I didn't look.",
              choice("Let Piroska explain. Wait for her by your case.",13,needs=invite),
              choice("That number is still drawing a meal.",14,needs=keep),
              choice("There's a vacancy at the press.",22,needs=pending(),
                     apply=[mark("answer"),mark("settled")]),
              choice("I'll give you a minute.")),
         line(13,"Would you ask her to come over? [short pause] I'll be by the old cab rank.",apply=[mark("asked")],greeting=[yes("asked"),no("waiting"),*pending(),living(PIROSKA),no("ledger"),no("truth")]),
         line(14,"Don't tell them they missed a name. Last time, they stopped the whole floor's meals.",
              choice("I'll keep quiet. The extra portion goes to the night shift.",15,needs=keep,
                     apply=[mark("nights"),mark("settled")]),
              choice("I haven't decided.")),
         line(15,"She'd have wanted the night shift to have it.",greeting=[yes("nights")]),
         line(20,"They want the name of everyone who slept in that room.",greeting=[yes("notified")]),
         line(21,"I've got a shift in the morning. [short pause] She showed me how to work the pedal.",greeting=[yes("met")]),
         line(22,"I'm going to put my name down for the press. Do you think they'll mind?",greeting=[yes("answer")]),
         line(23,"I saw you take that from her.",greeting=[yes("forced"),is_set("heard_threat."+JAN+"."+PIROSKA)]),
         line(24,"Piroska too? [short pause] Who's left at the laundry?")],
        "Have you heard anything?")

def presser(p):
    n=p.npc(PIROSKA)
    n.returning.line=en("Keep your voice down.")
    alive=[*pending(),living(JAN),free(JAN),free(PIROSKA)]
    # She can hear about the arrival from the passenger, a reader, or
    # someone who recognised his mother's apron on the doorstep.
    meeting=[*alive,no("waiting")]
    keep=[*pending(),no("waiting")]
    n.nodes = [
        line(0,"Watch the steps for me. [short pause] I'm looking for a man with a strip of blue cloth tied to his case.",
             choice("Who is he?",10),
             choice("I read what you wrote on the column.",11,needs=[yes("post")]),
             choice("His mother is still on the issue list.",11,needs=[yes("ledger")]),
             choice("There's a note from Jan behind the stand.",17,
                    needs=[yes("slip"),no("post"),no("ledger")]),
             choice("[Intelligence 6] The stamp said Farkas. That's not your name.",11,
                    needs=[yes("window"),no("ledger"),no("post"),action("stat",name="int",op=">=",value=6)]),
             choice("Jan told me his mother works the press.",11,needs=[yes("spoke"),no("post"),no("ledger")]),
             choice("I'll have a look."),apply=[mark("thread"),mark("known")]),
        line(10,"Jan Farkas. His mother worked the press next to mine. We shared a pair of gloves.",
             choice("I recognise the cloth. Why isn't his mother here?",11,needs=[yes("case")]),
             choice("I'll look for his case."),apply=[mark("name")]),
        line(11,"Ilona died in February. They gave away her room. [short pause] They didn't stop the meals.",
             choice("Didn't you write to him?",12,needs=[no("letters")]),
             choice("He asked you to meet him by the case.",13,needs=[*meeting,yes("asked")]),
             choice("The 7.16. He left a note. The checked bag is beside the bench.",13,
                    needs=[*meeting,no("asked"),yes("slip"),yes("case")]),
             choice("[Speech 35] Take the packet to the old rank. You can tell him over a meal.",13,
                    needs=[*meeting,no("asked"),*either(no("slip"),no("case")),
                           action("skill",name="speech",op=">=",value=35)]),
             choice("Jan is dead.",18,needs=[*keep,gone(JAN),no("mourned")]),
             choice("Leave it off the roll. Feed the night shift.",15,needs=keep),
             choice("[Strength 6] Give me that packet or I'll break your fingers.",needs=[
                    *keep,is_set("ir_lodger"),is_set("ir_lodger_served"),
                    action("stat",name="str",op=">=",value=6),action("npc_parcel",target=PIROSKA),
                    is_set("threatened."+PIROSKA,False)],
                    apply=[action("threaten",target=PIROSKA),action("pass_parcel",target=PIROSKA),
                           mark("forced"),give(BLOCK)]),
             choice("I need to think about this."),
             apply=[mark("truth")],greeting=[yes("truth"),*pending(),no("waiting")]),
        line(12,"I wrote three times. Each time they sent it back with a different number on it.",
             choice("About that card.",11),choice("I'll look for him."),apply=[mark("letters")]),
        line(13,"I can take him her packet. [short pause] Get him to wait by the bench. I'll come when I'm through here.",apply=[mark("waiting"),
             journal("Wait by the suitcase at the old cab rank. Piroska needs to collect the packet first.")]),
        line(14,"Don't say his name at the window. They've got a microphone under the lip.",greeting=[yes("waiting"),no("closed"),living(JAN),
             is_set("ir_lodger",False)]),
        line(15,"I'll put it aside for the night shift. [short pause] They get the water when we're done with it.",apply=[mark("nights"),mark("settled")],greeting=[yes("nights")]),
        line(16,"You told him? [short pause] Thank you. I couldn't start that letter again.",greeting=[yes("answer")]),
        line(17,"That's his writing. Same way he used to sign the laundry book.",
             choice("What's his mother's number?",11),choice("I'll check the steps.")),
        line(18,"Her son was on that train. [short pause] And now he's gone too.",
             choice("Keep the number. The night shift could use it.",15,needs=keep),
             choice("I'm sorry."),apply=[mark("mourned")]),
        line(19,"They sent the card back. [short pause] Now the light stays red.",greeting=[yes("filed"),yes("refused")]),
        line(20,"He'll have to take the left glove. That's the one she always wore.",greeting=[yes("met")]),
        line(21,"I'll meet him at the bench. [short pause] Keep the patrol out of it.",greeting=[yes("waiting"),no("closed"),living(JAN),
             is_set("ir_lodger")])]
    # Finish the physical window exchange first, even if the player
    # made the agreement on the way into the square the night before.
    come=duty("bc_press","Take the packet to the cab rank",at=PRESS,yaw=157,
              needs=[*attentive(),is_set("ir_lodger"),is_set("ir_lodger_served")])
    n.actor.packages.insert(0,come)
    n.actor.packages.insert(1,duty("bc_denied","Wait out of sight behind the paper stand",
        at=(-486,-469,-41),yaw=43,needs=[yes("filed"),is_set("ir_lodger")]))
    sack=duty("bc_mail","Send the packet with the night collection",at=(604,380,-41),yaw=44,
              needs=[yes("nights"),no("sent"),is_set("ir_lodger"),is_set("ir_lodger_served")])
    sack.arrival_gesture="give"
    n.actor.packages.insert(0,sack)
    return n


def delivery(p):
    # This is a different service from the cobbler's favour. No use of
    # the boot quest's receipt or rewards. Access starts at the actual
    # handover, not at the dialogue, on both sides of the linen door.
    place(p,SQUARE,87,"zone",(604,380,-48),name="sq_check_sack",size=[52,56,122],
          display_name=en("Night collection"))
    event(p,"bc_dock","when",action("pass_parcel",target=PIROSKA),mark("sent"),
          journal("The night shift got the packet. I can use the linen door at the Gas Works."),
          where=SQUARE,needs=[yes("nights"),no("sent"),living(PIROSKA),is_set("ir_lodger_served"),
                              action("npc_parcel",target=PIROSKA),
                              action("npc_zone",name="sq_check_sack",target=PIROSKA,at_post=1.25)])
    for cell in (WASH, INDUSTRIAL):
        event(p,"bc_pass_"+cell,"when_loaded",fire("rpm_d_linen_use","Unlock"),
              where=cell,needs=[yes("sent")],once=False)


def blue_check(p):
    remember(p)
    delivery(p)
    scraps(p)
    jan=passenger(p)
    woman=presser(p)
    jan.actor.shared_vitals=True
    for npc,title,key in ((jan,"Passenger","name"),(woman,"Laundry worker","known")):
        npc.intro_name,npc.name_flag=en(title),"bc_"+key
    # Death or assault on the way interrupts the meeting. The public record is
    # independent of both actors. Never respawn either of them to finish.
    event(p,"bc_break","when",action("flag",name="bc_waiting",value=0),
          journal("No one is coming to the bench. The public window has the laundry roll."),
          needs=[*pending(),yes("waiting"),*either(gone(JAN),gone(PIROSKA),unavailable(JAN),unavailable(PIROSKA))])
    place(p,SQUARE,86,"zone",(-406,-72,-47),name="sq_check_meet",size=[151,114,119],
          display_name=en("Old cab rank"))
    at=[*pending(),yes("waiting"),is_set("ir_lodger_served"),is_set("ir_lodger"),
        action("near",target=JAN,value=240)]
    for who in ACTORS:
        at.extend([living(who),free(who),action("npc_zone",name="sq_check_meet",target=who,at_post=.65)])
    for speaker,cue,words in ((jan,"apron","You worked with her. [short pause] Why didn't she come?"),
                              (woman,"press","Here. Eat first. I'll tell you about your mother.")):
        bark = Bark(cue,"custom")
        bark.text,bark.value=en(words),cue
        speaker.actor.barks.append(bark)
        listener=JAN if speaker is woman else PIROSKA
        event(p,"bc_"+cue,"when",action("bark",target=speaker.targetname,value="custom",
                                        cue=cue,listener=listener),
              where=SQUARE,needs=list(at))
        at.append(action("event",name="bc_"+cue))
    # Give only after the two speakers have met in the world. Re-test
    # hands and positions after a fight, save/load or interruption.
    event(p,"bc_received","when",action("pass_parcel",target=PIROSKA,recipient=JAN),mark("met"),
          where=SQUARE,needs=[*at,action("npc_parcel",target=PIROSKA,recipient=JAN)])
    event(p,"bc_leave","when",mark("parted"),where=SQUARE,needs=[yes("met"),
          action("npc_zone",name="sq_check_meet",target=PIROSKA,quiet=True)])
