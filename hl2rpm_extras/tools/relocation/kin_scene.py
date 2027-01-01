"""Next of Kin. The open police docket at West Station is bait.

The victim, the person passing on a name and the arresting officer are
distinct NPCs. Completing a conversation never moves or arrests anyone.
"""
from story import (STATION, WARD, LEV, RESIDENTS, CONTROL, STUB, Faction,
                   action, actor, choice, duty, en, event, fire, flag, give,
                   is_set, journal, line, model, place, task, tokens, trust,
                   reputation)

ESZTER = "c27_eszter"
HAVAS = "c27_havas"
LIAISONS = "c27_liaisons"
KIN = "c27_kin"
CART = (444, 154, 5)
TRAIN = (-132, 77, 5)
DESK = (204, -286, 5)
HOLD = (117, -296, 5)
REFUGE = (-472, 57, 5)
ROLL = (381, -191, 5)
ORDER = (471, 58, 5)


def yes(key):
    return is_set("kin_"+key)


def no(key):
    return is_set("kin_"+key, False)


def mark(key):
    return flag("kin_"+key)


def living(who):
    return action("alive", target=who)


def dead(who):
    return {**living(who), "not": True}


def at(who, post, seconds=.24):
    return action("npc_zone", target=who, name="kin_at_"+post, at_post=seconds)


def pending():
    return [no("done"), no("lost"), living(ESZTER)]


def next_of_kin(p):
    liaison = Faction(LIAISONS)
    liaison.name = en("Block representatives")
    liaison.player = "neutral"
    liaison.relations = {CONTROL: "friend", RESIDENTS: "neutral"}
    for other in p.factions:
        other.relations[LIAISONS] = "friend" if other.id == CONTROL else "neutral"
    p.factions.append(liaison)
    q = model.Quest(KIN)
    q.title = en("Next of Kin")
    q.desc = en("Eszter saw her husband's case come off the train. No sign of him.")
    s = model.Stage()
    s.title = en("Left in plain sight")
    s.desc = en("The black case is on a trolley below the Gas Works sign. "
                "Havas takes names for Civil Protection.")
    s.objectives = [
        task("cart", "Read the clipboard on the trolley by the barred window.", "cond",
             "kin_list", optional=True, checks=[yes("sheet")]),
        task("who", "Help Eszter get away or see Havas through to Control.", "cond",
             ESZTER, checks=[yes("done")]),
    ]
    s.final = True
    q.stages = [s]
    q.xp = 15
    p.quests.append(q)

    for rid, post, xyz, extent in (
            (34, "report", DESK, [76, 84, 135]),
            (35, "held", HOLD, [67, 77, 135]),
            (36, "shelter", REFUGE, [92, 88, 145]),
            (37, "roll", ROLL, [92, 99, 135]),
            (38, "grille", (516, 122, 0), [150, 196, 125]),
            (39, "officer", (121, -380, 0), [132, 118, 136]),
            (40, "order", ORDER, [58, 66, 135])):
        place(p, STATION, rid, "zone", xyz, name="kin_at_"+post, size=extent)

    event(p, "kin_saw", "zone_enter", mark("near"), where=STATION, target="kin_at_grille")
    # Reading the order or altering it can precede meeting either actor.
    # A sighting of the attendant's destination is not proof of absence.
    event(p, "kin_read", "use", mark("sheet"),
          journal("W-081    Leave case on view. Hold first person to claim it. "
                  "One supplement on identification."),
          where=STATION, target="kin_list", once=False, needs=[no("blank"), no("called")])
    event(p, "kin_draw", "confirm_use", mark("blank"), mark("lifted"),
          journal("The reporting copy tears free. The office still has the original."),
          where=STATION, target="kin_list", once=False,
          needs=[*pending(), yes("sheet"), no("blank"), no("named"), no("away"), living(HAVAS),
                 at(HAVAS, "roll"), action("skill", name="sneak", op=">=", value=30)],
          prompt="[Sneak 30] Havas is counting the line. Pull out the reporting copy?")
    event(p, "kin_blank", "use", journal("W-081    No claimant. The carbon is missing."),
          where=STATION, target="kin_list", once=False, needs=[yes("blank")])
    event(p, "kin_counter", "use", journal("W-081    Identification received at Control."),
          where=STATION, target="kin_list", once=False, needs=[yes("called")])
    event(p, "kin_start", "when", mark("open"), action("quest_start", quest=KIN),
          needs=[yes("asked"), no("open"), no("lost"), living(ESZTER)])
    event(p, "kin_death", "kill", mark("lost"), target=ESZTER)
    event(p, "kin_fail", "when", mark("failed"), action("quest_fail", quest=KIN),
          journal("Eszter died. Her husband's case is still at the station."),
          needs=[yes("open"), dead(ESZTER), no("done")])
    # Before the report reaches the officer, losing either participant
    # breaks the chain. After the call, Havas is no longer necessary.
    for who, role in ((WARD, "unit"), (HAVAS, "clerk")):
        event(p, "kin_interrupted_"+role, "when", mark("broken"),
              journal("No one took the name. Find Eszter by the train."),
              needs=[*pending(), yes("named"), no("called"), no("away"), no("broken"), dead(who)])
    # Give a player who changes their mind time to cross the tracks.
    # Havas has to go back to the order even if he was counting workers.
    event(p, "kin_endorse", "when", mark("signed"),
          where=STATION, needs=[*pending(), yes("named"), no("away"), no("broken"),
                                living(HAVAS), living(WARD), at(HAVAS, "order", 5.2)])
    event(p, "kin_call", "when", mark("called"), fire("ws_kin_pa", "PlaySound"),
          journal("Control has the name. Eszter has been called to the booth."),
          where=STATION, needs=[*pending(), yes("named"), no("away"), no("broken"),
                                yes("signed"), living(HAVAS), living(WARD),
                                at(HAVAS, "report", 3.), at(WARD, "officer")])
    # Distrust is personal. Do not cross the resident panic threshold
    # (-25) just by speaking, or she will flee the unit instead of waiting.
    # Witnessed threats and assaults still use the normal conduct system.
    event(p, "kin_detained", "when", mark("held"), mark("done"), flag("gw_listed"),
          trust(HAVAS, 18), trust(ESZTER, -24), reputation(CONTROL, 2),
          reputation(LIAISONS, 3), reputation(RESIDENTS, -2),
          journal("Control is holding Eszter. Your name is on the works train roll at platform four."),
          where=STATION, needs=[*pending(), yes("called"), no("away"), living(WARD),
                                at(ESZTER, "held"), at(WARD, "officer")])
    # A dead guard cannot keep a person at the booth. This does not
    # undo a previous betrayal, grant rescue credit twice or reset the roll.
    event(p, "kin_unheld", "when", mark("released"),
          journal("Eszter left the booth. She saw who gave her name."),
          where=STATION, needs=[yes("held"), living(ESZTER), dead(WARD), at(ESZTER, "shelter")])
    event(p, "kin_clear", "when", mark("safe"), mark("done"), trust(ESZTER, 18),
          reputation(RESIDENTS, 2), journal("Eszter reached the baggage doors. She has a message for you."),
          where=STATION, needs=[*pending(), yes("away"), no("named"), at(ESZTER, "shelter")])
    event(p, "kin_retracted", "when", mark("safe"), mark("done"),
          journal("Eszter made it to the baggage doors. No one collected the supplement."),
          where=STATION, needs=[*pending(), yes("away"), yes("named"), at(ESZTER, "shelter")])
    passenger(p)
    representative(p)
    # These two placements postdate the shipped station. RestoreNewResidents
    # uses the durable identity to add a missing resident once, respecting
    # wounded actors, recorded deaths and saves inside a spawn hull.
    for resident in (ESZTER, HAVAS):
        p.npc(resident).actor.shared_vitals = True


def passenger(p):
    idle = duty("kin_notices", "Read the departures", at=(-172, -169, 5), yaw=-117)
    idle.start, idle.duration = 11., 5.
    approach = [*pending(), no("away")]
    uncaught = [*approach, no("called")]
    escort = [yes("called"), living(WARD), no("away")]
    leave = [mark("asked"), mark("away")]

    def message():
        return choice("I can take a message.", 20,
                      needs=[no("news"), is_set("sq_no_vendor", False)],
                      apply=[mark("news")])

    actor(p, ESZTER, "Eszter", RESIDENTS, "humans/group01/female_02",
          [(STATION, 17, TRAIN, 162, [])], [
              duty("kin_detain", "Report to the booth", at=HOLD, yaw=-88, needs=escort),
              duty("kin_exit", "Get behind the arriving train", at=REFUGE, yaw=151, needs=[yes("away")]),
              duty("kin_leave", "Leave the booth", at=REFUGE, yaw=151, needs=[yes("held"), dead(WARD)]),
              idle, duty("kin_wait", "Watch the last coach", at=TRAIN, yaw=162),
          ], [
              line(0, "Please, just a minute. [short pause] Did anyone get off after you? "
                      "That's my husband's case on the trolley.",
                   choice("How do you know it's his?", 10, needs=[*uncaught, no("asked")]),
                   choice("I'll find out why it's there.", 11, needs=[*uncaught, no("asked")],
                          apply=[mark("asked")]),
                   choice("I read the order. They're waiting for someone to claim it.", 12,
                          needs=[*uncaught, yes("sheet"), no("blank"), no("named"), living(WARD), living(HAVAS)], apply=leave),
                   choice("[Intelligence 6] They locked the window and left his case outside. It's bait.", 12,
                          needs=[*uncaught, living(HAVAS), yes("near"), no("sheet"), no("blank"), no("named"), living(WARD),
                                 action("stat", name="int", op=">=", value=6)], apply=leave),
                   choice("The case will go down as unclaimed. Don't go near that trolley.", 13,
                          needs=[*uncaught, yes("blank"), living(WARD)], apply=leave),
                   choice("Havas is looking for you. Take the long way round the train.", 14,
                          needs=[*uncaught, yes("deal"), no("blank"), no("named"), no("sheet"), living(WARD), living(HAVAS)], apply=leave),
                   choice("I told Havas. He's on his way to Control. Go, now.", 15,
                          needs=[*uncaught, yes("named"), no("broken"), living(WARD), living(HAVAS)],
                          apply=[*leave, mark("admitted"), trust(ESZTER, -9), trust(HAVAS, -12)]),
                   choice("There's no one to take his report. Get off this platform.", 16,
                          needs=[*approach, dead(WARD)], apply=leave),
                   choice("Havas is dead. Go to the blue doors before they send someone else.", 16,
                          needs=[*uncaught, dead(HAVAS), no("blank"), living(WARD)], apply=leave),
                   choice("I didn't see him."), apply=[mark("met")]),
              line(10, "The old handle used to cut his fingers. I sewed a piece of my belt round it.",
                   choice("Let me have a look.", 11, apply=[mark("asked")]),
                   choice("Sorry. I have to go.")),
              line(11, "There's a man over there asking people for their names. [short pause] "
                       "Mine's Eszter. Just between us."),
              line(12, "And I nearly went over there. [short pause] I'll wait by the baggage doors."),
              line(13, "You'd better let me go first. Then we don't have to know each other."),
              line(14, "All right. If he comes back, you never saw me."),
              line(15, "What did you do that for? [short pause] Get away from me."),
              line(16, "I know the way. Give me a minute."),
              line(17, "They've got my name. [short pause] How did they get my name?",
                   greeting=[yes("called"), no("held"), living(WARD), no("away")]),
              line(18, "He said I'd only have to sign for it. [short pause] Now he won't let me go.",
                   greeting=[yes("held"), living(WARD)]),
              line(19, "The man at the newspaper kiosk still puts messages in the window. "
                       "Do you think he'd put one up for me?", message(), choice("Not now."),
                   greeting=[yes("safe"), no("named"), no("news"), is_set("sq_no_vendor", False)]),
              line(20, "Two cups. Just those two words. [short pause] He'll know I'm here."),
              line(21, "If he ever comes looking, at least he'll know where to start.",
                   greeting=[yes("posted")]),
              line(22, "The little green kiosk, across the square. Ask for Lev.",
                   greeting=[yes("news"), no("posted"), is_set("sq_no_vendor", False)]),
              line(23, "I can see the whole train from here. I'll stay until it goes.",
                   greeting=[yes("safe"), no("named"), no("posted"), is_set("sq_no_vendor")]),
              line(24, "You needn't wait with me.", greeting=[yes("released")]),
              line(25, "All that for a place on a train. [short pause] Leave me alone.",
                   greeting=[yes("safe"), yes("named")]),
              line(26, "Not here. Wait till we're round the other side.", greeting=[yes("away"), no("done")]),
              line(27, "I can walk on my own.", greeting=[yes("held"), dead(WARD), no("released")]),
          ], "Did you see him?")


def representative(p):
    # When he is away, replacing the reporting copy also requires that
    # he has physically arrived at the head count. No global clock check.
    count = duty("kin_roll", "Count relief workers", at=ROLL, yaw=184)
    count.start, count.duration = 11., 3.
    review = duty("kin_review", "File the evening list", at=DESK, yaw=-128)
    review.start, review.duration = 19., 2.
    active = [*pending(), no("called"), no("blank"), no("away"), living(WARD)]
    clean = [*active, no("named")]
    silence = [mark("blank"), mark("deal")]
    endorse = duty("kin_sign", "Check the reporting copy", at=ORDER, yaw=-4,
                   needs=[*active, yes("named"), no("signed"), no("broken")])
    endorse.arrival_gesture = "hg_puncuate_down"
    actor(p, HAVAS, "Havas", LIAISONS, "humans/group01/male_06",
          [(STATION, 18, CART, -41, [])], [
              endorse,
              duty("kin_notify", "Identify a claimant to the unit", at=DESK, yaw=-128,
                   needs=[*active, yes("named"), yes("signed"), no("broken")]),
              duty("kin_confirm", "Witness the identification", at=ROLL, yaw=-155,
                   needs=[yes("called"), no("done")]),
              count, review, duty("kin_clerk", "Take names for Control", at=CART, yaw=-41),
          ], [
              line(0, "You see that case? [short pause] If anybody comes asking for it, I'd like a word with them.",
                   choice("Do you work here?", 10),
                   choice("What's a name worth?", 11, needs=clean, apply=[mark("deal")]),
                   choice("Eszter recognized it. She's his wife.", 12,
                          needs=[*clean, yes("asked")],
                          apply=[mark("named"), mark("deal")]),
                   choice("[Speech 35] You've got the wrong case. Both initials have to match.", 13,
                          needs=[*clean, yes("sheet"), action("skill", name="speech", op=">=", value=35)],
                          apply=[*silence, mark("bluff")]),
                   choice("[6 tokens] There's your supplement. Nobody asked.", 14,
                          needs=[*clean, yes("deal"), tokens(6)],
                          apply=[action("money", value=-6), *silence, trust(HAVAS, 4)]),
                   choice("[Strength 7] Leave her out of this or I'll put you on the next train myself.", 15,
                          needs=[*clean, yes("met"), action("stat", name="str", op=">=", value=7)],
                          apply=[*silence, trust(HAVAS, -25), reputation(LIAISONS, -2)]),
                   choice("No one's asked me.")),
              line(10, "I represent the block. I get the end room, the one with its own tap. "
                       "They like a man who keeps his eyes open.",
                   choice("What would I get?", 11, needs=clean, apply=[mark("deal")]),
                   choice("Enjoy your room.")),
              line(11, "A seat on the works train. [short pause] I get a little extra on my card. No queue for either of us."),
              line(12, "Eszter. [short pause] You wait here. I'll tell the officer."),
              line(13, "Let me see. [short pause] They do, usually. Best leave this one blank."),
              line(14, "That's a day's pay. [short pause] Very well. We never spoke."),
              line(15, "There's no need for that. Look. [short pause] I've crossed it out."),
              line(16, "Give me a moment. I need to see the unit.",
                   greeting=[yes("named"), no("done"), no("away"), no("called"),
                             no("broken"), living(WARD), living(ESZTER)]),
              line(17, "Quiet. They're calling her.", greeting=[yes("called"), no("done"), living(WARD), living(ESZTER)]),
              line(18, "Platform four. They'll wave you on. [short pause] Here, you can have the spare.",
                   choice("I'll take it.", 19, needs=[no("paid")],
                          apply=[give(STUB), mark("paid")]), choice("Keep it."),
                   greeting=[yes("held"), no("paid"), living(WARD)]),
              line(19, "Don't show them both halves together."),
              line(20, "My copy's missing. Whose idea was it to leave this out here?", greeting=[yes("lifted")]),
              line(21, "Nobody asked. [short pause] Isn't that what we agreed?", greeting=[yes("blank"), no("lifted")]),
              line(22, "The works train's just there. First van behind the engine.",
                   greeting=[yes("paid"), living(WARD)]),
              line(23, "They'll want an account of this.", greeting=[dead(WARD), no("blank")]),
              line(24, "She was right here. Who told her?", greeting=[yes("away"), yes("named"), no("blank"), living(WARD)]),
              line(25, "I don't get a supplement for a body.", greeting=[yes("lost"), no("blank"),
                   living(WARD), no("away"), no("held")]),
          ], "Yes?")


def kiosk_choices():
    # Lev can only react to the information that reaches the kiosk.
    return [
        choice("Eszter asked me to leave two words. Two cups.", 42,
               needs=[yes("news"), no("posted"), is_set("sq_grief", False)]),
        choice("I gave Control Eszter's name. They kept her at the booth.", 43,
               needs=[yes("held"), no("confessed"), is_set("sq_grief", False)]),
    ]


def kiosk_lines():
    return [
        line(42, "Two cups. [short pause] That's the third time she's left that message. "
                 "I'll put it up by the tram times. Here. Something for the walk.",
             apply=[mark("posted"), trust(LEV, 8), give("rpm_ration")]),
        line(43, "And now you want to stand here reading people's names? "
                 "I'll take messages. The rest goes back under the counter.",
             apply=[mark("confessed"), trust(LEV, -24)]),
    ]
