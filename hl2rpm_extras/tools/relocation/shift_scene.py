"""The works train, two workmen's boots and the cost of a missing right one."""
from story import (STATION, INDUSTRIAL, WASH, ANDOR, NELLI, BOOTS, PAIR, BOOT_JOB,
                   PORTERS, RESIDENTS, action, actor, carrying, choice, duty, en, event,
                   fire, flag, give, is_set, journal, line, model, place, reputation,
                   rpgdata, take, task)


def trains(p):
    # A name in the relief book is independent of the paper Judit hands
    # over. He can hire you after she leaves or sign you on before you meet.
    # The receiving platform always offers a return, including a direct
    # map start or the loss of either NPC. A ride advances time on arrival.
    event(p, "gw_pass", "when", flag("gw_listed"), where=STATION,
          needs=[is_set("ws_relief"), is_set("gw_listed", False)])
    event(p, "gw_west", "map_enter", flag("gw_home"), flag("gw_arrived"),
          where=INDUSTRIAL, once=False)
    event(p, "gw_no_man", "kill", flag("gw_no_man"), target=ANDOR)
    event(p, "gw_no_desk", "kill", flag("gw_no_desk"), target=NELLI)
    event(p, "gw_check", "use", journal("Relief only. See Andor beside the goods engine."),
          where=STATION, target="gw_step", once=False,
          needs=[is_set("gw_listed", False), is_set("gw_no_man", False)])
    event(p, "gw_book", "confirm_use", flag("gw_listed"), flag("gw_forged"),
          reputation(PORTERS, -2), journal("One extra name on the roll. Board at the yellow step."),
          where=STATION, target="gw_step", once=False,
          needs=[is_set("gw_listed", False), is_set("gw_no_man")],
          prompt="Forge an entry on the relief roll? The porters will notice.")
    for key, where, pass_id, prompt in (
            ("works", STATION, "gw_listed", "Gasworks"),
            ("west", INDUSTRIAL, "gw_home", "West Station")):
        event(p, "gw_ride_"+key, "confirm_use", fire("rpm_d_ride_"+key+"_travel", "BoardService"),
              target="gw_step", where=where, needs=[is_set(pass_id)], once=False,
              prompt=prompt)


def boots(p):
    for item, title, desc in (
            (BOOTS, "Two left boots", "Size eleven. The heel plates are stamped 16 and 61."),
            (PAIR, "Size elevens", "One left and one right. Both marked 16.")):
        p.items.append(rpgdata.ItemDef(id=item, base="generic", category="misc", name=en(title),
                       desc=en(desc), model="models/props_junk/shoe001a.mdl",
                       quest=True, weight=0., value=0))

    q = model.Quest(BOOT_JOB)
    q.title = en("Two Left Feet")
    q.desc = en("Andor needs both boots for a man on the points. The wash house has sent back two left ones.")
    s = model.Stage()
    s.title = en("Size eleven")
    s.desc = en("Board the goods train at the yellow step on Platform Four. "
                "The wash house stands across the weighing yard, under the red clock tower.")
    s.objectives = [
        task("desk", "Ask Nelli at the wash house about the two boots.", "cond", NELLI,
             checks=[is_set("gw_seen")]),
        task("cost", "Decide how the wash house should account for number 16.", "cond", NELLI,
             checks=[is_set("gw_settled")]),
        task("return", "Report to Andor on Platform Four.", "cond", ANDOR,
             checks=[is_set("gw_paid")]),
    ]
    s.final = True
    q.stages = [s]
    q.fail_on_kill = [ANDOR, NELLI]
    q.xp = 18
    p.quests.append(q)
    start = [is_set("gw_asked", False), is_set("gw_no_desk", False)]
    hired = is_set("gw_asked")
    free = is_set("gw_listed", False)
    listed = is_set("gw_listed")
    ready = is_set("gw_settled")
    open_job = [hired, is_set("gw_settled", False), is_set("gw_no_man", False), carrying(BOOTS)]
    waiting = [ready, is_set("gw_paid", False)]
    home = is_set("gw_paid")
    spare = is_set("gw_spare")
    not_spare = is_set("gw_spare", False)
    took = is_set("gw_recall")
    patched = is_set("gw_patch")
    spared = is_set("gw_cover")

    def report(tag, value, rep):
        return [take(PAIR), flag("gw_paid"), flag(tag), action("money", value=value),
                reputation(PORTERS, rep)]

    def take_job():
        return choice("I'll take them to the wash house.", 12, needs=start,
                      apply=[flag("gw_listed"), flag("gw_asked"), give(BOOTS),
                             action("quest_start", quest=BOOT_JOB)])

    actor(p, ANDOR, "Andor", PORTERS, "humans/group02/male_02",
          [(STATION, 16, (421, 774, 4), -62, [])], [
              duty("gw_roll", "Take the roll beside the goods engine", yaw=-62),
          ], [
              line(0, "If that's your train, you're standing on the wrong side. [short pause] This one's for the gasworks.",
                   choice("I need work.", 10, needs=start),
                   choice("Who's allowed on?", 11),
                   choice("[Speech 30] Put me down for a double shift.", 13,
                          needs=[free, action("skill", name="speech", op=">=", value=30)],
                          apply=[flag("gw_listed"), flag("gw_double")]),
                   choice("I'll find my own way.")),
              line(10, "My pointsman came to work in his socks. [short pause] Look what they sent him from the wash house.",
                   choice("Two left boots?", 14), take_job(), choice("Not my size.")),
              line(11, "Relief workers. Anyone with a call slip, or a name in this book.",
                   choice("Anything I could do?", 10, needs=start),
                   choice("I'm on the list.", 12, needs=[listed]), choice("Right.")),
              line(12, "First van behind the engine. Yellow step. [short pause] Across the yard at the other end, ask for Nelli."),
              line(13, "A double? [short pause] All yours. First van, yellow step. You can change your mind on the way over."),
              line(14, "Sixteen and sixty-one. Somebody's reading the numbers upside down.", take_job(),
                   choice("I can't help.")),
              line(15, "I've got you down for relief. [short pause] Mind doing something for me while you're over there?",
                   choice("What do you need?", 10, needs=start),
                   choice("Which van?", 12), choice("I've got enough to do."), greeting=[listed, *start]),
              line(16, "I lent him my socks. [short pause] He's wearing both pairs now.",
                   choice("Where do I find Nelli?", 12), choice("I'll get on it."),
                   greeting=[hired, is_set("gw_settled", False), is_set("gw_no_desk", False)]),
              line(17, "Well? [short pause] Are we still walking round in circles?",
                   choice("A pair. They took the right one back from Janos.", 18,
                          needs=[*waiting, took, carrying(PAIR)], apply=report("gw_returned", 9, 2)),
                   choice("They've written them off. Six tokens will come out of your pay.", 19,
                          needs=[*waiting, spared], apply=[flag("gw_paid"), reputation(PORTERS, -2)]),
                   choice("One repaired pair, size eleven. No deductions.", 20,
                          needs=[*waiting, patched, carrying(PAIR)], apply=report("gw_returned", 12, 3)),
                   choice("I need another minute."), greeting=waiting),
              line(18, "Janos? [short pause] He's the man who taught me the points."),
              line(19, "Six? [short pause] That's a day's money. I'll tell him to keep the socks."),
              line(20, "Look at that. [short pause] You've even put a new plate on the heel."),
              line(21, "I owe you one for that pair. [short pause] Try the linen door next time. It's round the back.",
                   greeting=[home, patched]),
              line(22, "I'll pay for my own mistakes. Hers too, apparently.", greeting=[home, spared]),
              line(23, "Funny. Even with the boots, he's still limping.", greeting=[home, took]),
              line(24, "No one at the desk. [short pause] They're still taking people on for yard work.",
                   choice("Put my name in.", 12, needs=[free], apply=[flag("gw_listed")]),
                   choice("Which van?", 12, needs=[listed]), choice("Some other time."),
                   greeting=[is_set("gw_no_desk"), is_set("gw_settled", False)]),
          ], "Still here?")
    # The wearer of No. 61 needs only rights. Last winter Nelli took a
    # right marked 16 in exchange for his unused left. A rejected boot from
    # the drying room can be repaired at the last or on the player's own.
    decision = [*open_job, is_set("gw_seen")]

    def pack(result):
        return [take(BOOTS), flag("gw_settled"), flag(result)]

    def settlement():
        return [
            choice("Recall the right boot. Sixteen needs his pair.", 13,
                   needs=decision, apply=[*pack("gw_recall"), give(PAIR), reputation(RESIDENTS, -2)]),
            choice("Write them off against the railway.", 14,
                   needs=decision, apply=[*pack("gw_cover"), reputation(RESIDENTS, 1)]),
        ]

    usable = [*open_job, is_set("gw_search"), not_spare]
    # The use volume is a separate brush. A hidden prop by itself
    # would leave a use prompt on the empty shelf after a pickup.
    shelf = [fire("gw_old_shoe", "Disable"), fire("gw_rail", "Kill")]
    event(p, "gw_old", "use", flag("gw_spare"), *shelf,
          journal("A right boot in eleven. The sole is hanging off. Take it to the last by the press or ask Nelli."),
          target="gw_rail", where=WASH, needs=usable)
    event(p, "gw_dry", "map_enter", *shelf, where=WASH, needs=[spare], once=False)
    event(p, "gw_last", "use", flag("gw_mended"), fire("gw_hammer", "PlaySound"),
          fire("gw_last", "Kill"), journal("The sole holds. Take the boot back to the counter."),
          target="gw_last", where=WASH, needs=[*open_job, spare])
    event(p, "gw_stowed", "map_enter", fire("gw_last", "Kill"), where=WASH,
          needs=[is_set("gw_mended")], once=False)
    event(p, "gw_no_last", "use", journal("A cobbler's last. There's still a heel plate in the jaws."),
          target="gw_last", where=WASH, needs=[not_spare], once=False)
    event(p, "gw_no_rail", "use", journal("Discarded footwear. The only right boot has a split sole."),
          target="gw_rail", where=WASH, needs=[is_set("gw_search", False)], once=False)

    event(p, "gw_idle_last", "use", journal("Someone has left a heel plate in the jaws."),
          target="gw_last", where=WASH, needs=[ready, spare, is_set("gw_mended", False)], once=False)

    def repair(text, *checks):
        return choice(text, 17, needs=[*decision, spare, *checks],
                      apply=[*pack("gw_patch"), give(PAIR), reputation(RESIDENTS, 2),
                             fire("gw_linen", "Trigger")])

    # The north door can be used both ways after the favour. The latches
    # are local to each BSP. The promise survives a reload on either side.
    event(p, "gw_inside", "map_enter", fire("gw_linen", "Trigger"),
          where=WASH, needs=[patched], once=False)
    event(p, "gw_outside", "map_enter", fire("rpm_d_linen_use", "Unlock"),
          where=INDUSTRIAL, needs=[patched], once=False)
    event(p, "gw_shut", "use", journal("Linen deliveries. Ask at the south counter."),
          where=INDUSTRIAL, needs=[is_set("gw_patch", False), is_set("bc_sent",False)], target="rpm_d_linen_use", once=False)

    actor(p, NELLI, "Nelli", RESIDENTS, "humans/group02/female_06",
          [(WASH, 11, (-36, -278, 4), -112, [])], [
              duty("gw_stand", "Issue clean clothes at the counter", yaw=-112),
          ], [
              line(0, "If you've come for a coat, come back on Thursday.",
                   choice("What day is it?", 20), choice("I'll be back.")),
              line(10, "Don't put those on the shelf. [short pause] Look at the soles. Those are both left feet.",
                   choice("Sixteen and sixty-one. Andor thinks you read them upside down.", 11,
                          needs=open_job, apply=[flag("gw_seen")]),
                   choice("I'll hold on to them."), greeting=[*open_job, is_set("gw_seen", False)]),
              line(11, "I can read. [short pause] Sixty-one is Janos. How many left boots do you think a man with one leg gets through?",
                   choice("You gave him both rights?", 12), choice("I need a minute.")),
              line(12, "His was worn through to the sock. I can take Sixteen's back. [short pause] Or write off the pair. The railway takes it out of Andor's pay. Six tokens.",
                   *settlement(),
                   choice("There's got to be another right boot.", 15, needs=[*decision, not_spare],
                          apply=[flag("gw_search")]),
                   choice("Give me a minute."), greeting=[*decision, not_spare]),
              line(13, "There you are. [short pause] Tell Andor he can have his socks back, too.", greeting=[took]),
              line(14, "Damaged in transit. [short pause] I'll tell him whose idea it was.", greeting=[spared]),
              line(15, "Drying room, past the big press. There's one on the rail at the far end. [short pause] You'd have to put a sole on it."),
              line(16, "Hold it up. [short pause] Let's see that heel.",
                   repair("The sole holds. Try it.", is_set("gw_mended")),
                   repair("[Repair 35] I can set the plate with a punch.", is_set("gw_mended", False),
                          action("skill", name="repair", op=">=", value=35)),
                   choice("I'll use the last by the press.", needs=[is_set("gw_mended", False)]),
                   *settlement(), choice("I need a minute.", needs=[is_set("gw_mended")]),
                   greeting=[*decision, spare]),
              line(17, "That'll hold. [short pause] I'll stamp it sixteen. Here. Take the linen door. It'll save you the walk round."),
              line(18, "Janos came in this morning. [short pause] First time in weeks I haven't had to hang his sock up to dry.",
                   greeting=[patched]),
              line(20, "I couldn't tell you. [short pause] They took the calendar down in March."),
          ], "Yes?")
