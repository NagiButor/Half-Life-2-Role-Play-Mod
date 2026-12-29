"""The Other Rail. A duplicate work number at the Market roadblock.

The shutter, a destroyed eye and the officer's clearance are independent
ways through the same crossing. Use a separate state for each physical
leg. A man still on the kerb cannot teach a lesson in the driver's cab.
"""
from story import (CONTROL, PORTERS, RESIDENTS, SQUARE, action, actor, choice,
                   duty, en, event, fire, flag, is_set, journal, line, model,
                   place, reputation, task)


ILKA = "c27_ilka"
PALI = "c27_pali"
POST = "c27_market"
JOB = "c27_otherrail"
EYE = "sq_market_eye"
STOP = (462, -736, -39)
HIDE = (1852, -1466, -37)
KERB = (1241, -1445, -40)
STEP = (-1323, -1410, -40)
CAB = (-1292, -1211, 0)
SHOW = (-1331, -1199, 0)
BAY = (-1160, -1405, -40)
UNIT = (1250, -980, -44)
DOCK = (1317, -1022, -44)


def other_rail(p):
    q = model.Quest(JOB)
    q.title = en("The Other Rail")
    q.desc = en("There's a tramway fitter behind the Market barrier. The number on his coat belongs to somebody else.")
    stage = model.Stage()
    stage.title = en("A borrowed number")
    stage.desc = en("The camera follows faces. Let it photograph you on the track nearest the station "
                    "or speak to Civil Protection at the kerb. A mail chit can be transferred at the public window opposite the stop.")
    stage.objectives = [
        task("release", "Decide what to do about Pali's borrowed number.",
             "cond", EYE, checks=[is_set("tr_decided")]),
        task("end", "Meet Pali on tram 412 or wait for him at the post.", "cond", PALI, checks=[is_set("tr_done")]),
    ]
    stage.final = True
    q.stages = [stage]
    q.xp = 28
    q.fail_on_kill = [PALI]
    p.quests.append(q)

    start = [flag("tr_open"), action("quest_start", quest=JOB)]
    fresh, active = is_set("tr_open", False), is_set("tr_open")
    alive = is_set("tr_dead", False)
    open_choice = [active, alive, is_set("tr_decided", False)]
    crossing = [is_set("tr_go"), alive, is_set("tr_done", False)]
    booked = is_set("tr_report")
    in_cab = action("npc_zone", name="tr_at_cab", target=PALI)
    at_cab = [*crossing, is_set("tr_cab"), is_set("tr_show", False), in_cab]
    learning = [*crossing, is_set("tr_cab"), is_set("tr_show")]
    clear = is_set("tr_kerb")
    away = is_set("tr_done")
    no_eye, powered = is_set("tr_broken"), is_set("tr_broken", False)
    stamp = is_set("tr_pass")
    photo = is_set("tr_picture")

    def release(method):
        return [flag("tr_decided"), flag("tr_go"), flag("tr_"+method)]

    # The north rail is at -1053. The post and the moving target are
    # deliberately outside this strip. Walking in front of an idle camera
    # is not proof that the eye actually photographed anyone.
    place(p, SQUARE, 54, "zone", (1696, -1066, -53), name="tr_north", size=[414, 247, 156])
    event(p, "tr_wrong", "signal",
          journal("Wrong side. Let the eye go green, then take the rail nearest the station."),
          where=SQUARE, target="tr_shutter", needs=[*open_choice, powered, action("zone", name="tr_north", **{"not": True})])
    event(p, "tr_photo", "signal", *release("picture"), reputation(CONTROL, -1),
          journal("The camera got my face. Pali is making for tram 412 by the chemist."),
          where=SQUARE, target="tr_shutter", needs=[*open_choice, powered, action("zone", name="tr_north")])
    event(p, "tr_damage", "signal", flag("tr_broken"), reputation(CONTROL, -3),
          where=SQUARE, target="tr_ruin")
    event(p, "tr_gap", "when", *release("dark"),
          journal("The camera is out. Look for Pali on the red tram by the chemist."),
          where=SQUARE, needs=[*open_choice, no_eye])
    event(p, "tr_out", "map_enter", fire(EYE, "Disable"),
          where=SQUARE, needs=[no_eye], once=False)
    event(p, "tr_shunt", "map_enter", fire(EYE, "Disable"),
          where=SQUARE, needs=[stamp, powered, is_set("tr_kerb", False), alive], once=False)
    event(p, "tr_resume", "when", fire(EYE, "Enable"), where=SQUARE,
          needs=[stamp, powered, {**clear, "or": True}, is_set("tr_dead")])
    event(p, "tr_dead", "kill", flag("tr_dead"), where=SQUARE, target=PALI)

    # One leg at a time. Force the first path around the island rather
    # than straight through the concrete, then board at the east end.
    for rid, label, at, size, where, conditions in (
        (55, "kerb", KERB, (111, 94, 126), "tr_kerb", [*crossing, is_set("tr_kerb", False)]),
        (56, "step", STEP, (103, 124, 131), "tr_step", [*crossing, clear]),
        (57, "cab", CAB, (110, 65, 110), "tr_cab", [*crossing, is_set("tr_step")]),
    ):
        name = "tr_at_"+label
        place(p, SQUARE, rid, "zone", at, name=name, size=list(size))
        event(p, "tr_reach_"+label, "when", flag(where), where=SQUARE,
              needs=[*conditions, action("npc_zone", name=name, target=PALI, at_post=.3)])
    place(p, SQUARE, 58, "zone", DOCK, name="tr_detain", size=[123, 102, 126])
    event(p, "tr_booked", "when", flag("tr_done"), flag("tr_held"), action("money", value=8),
          reputation(CONTROL, 2), reputation(PORTERS, -2), reputation(RESIDENTS, -2),
          journal("Eight tokens for identifying the missing fitter. Civil Protection has him."),
          where=SQUARE, needs=[booked, alive, is_set("tr_done", False), action("alive", target=POST),
                               action("npc_zone", name="tr_detain", target=PALI, at_post=.6)])
    # If the arrest has no one to take him in, the nominal informer
    # still loses standing with his crew. There is no arrest bounty.
    event(p, "tr_escape", "when", flag("tr_escaped"), flag("tr_done"), reputation(PORTERS, -2),
          journal("The unit is down. Pali slipped away from the gate."), where=SQUARE,
          needs=[booked, alive, is_set("tr_done", False), action("alive", target=POST, **{"not": True})])
    event(p, "tr_house", "map_leave", flag("tr_taken"), where=SQUARE, needs=[is_set("tr_held")])
    event(p, "tr_cab_here", "when",
          journal("Pali made it. Speak to him in the driver's cab at the front of 412."),
          where=SQUARE, needs=at_cab)

    def agree():
        return choice("I'll get him out.", 12, needs=[fresh, alive], apply=start)

    def track():
        return choice("Which rail?", 12, needs=open_choice)

    def unit():
        return choice("What about the officer?", 13)

    actor(p, ILKA, "Ilka", PORTERS, "humans/group02/female_02",
          [(SQUARE, 51, STOP, -38, [])],
          [duty("tr_stop", "Watch the Market road", at=STOP, yaw=-38)], [
              line(0, "Excuse me. Can you see a pair of brown boots, over by the yellow house? [short pause] Don't point.",
                   choice("Who's over there?", 10), choice("Sorry. I'm looking for someone myself.")),
              line(10, "My brother. He was down in the pit, lifting cable. The wall came through and the gang went off without him.",
                   choice("Can't he walk back?", 11), agree(), choice("I can't help you.")),
              line(11, "He's on a borrowed number. If they put a face to it, they'll have two men up against that wall.",
                   agree(), unit(), choice("That's between him and the man who lent it.")),
              line(12, "Take the rail nearest the station. Right up to the barrier. When that thing takes your picture, he'll move.",
                   choice("Where will he go?", 15), unit(), choice("I see it.")),
              line(13, "Tell him you're short a man on the railway. It helps if they know you at the yard.",
                   agree(), track(), choice("I'll think about it.")),
              line(14, "It'll follow you all the way to the corner. Mind, they'll keep a copy.",
                   track(), unit(), choice("How do I find Pali afterwards?", 15),
                   choice("Wish me luck."), greeting=open_choice),
              line(15, "The old six. Opposite the chemist. We used to take turns driving it.",
                   greeting=crossing),
              line(16, "He'll be out there till dark. [short pause] He's been trying to fix that lamp for six years.",
                   greeting=[away, is_set("tr_go"), alive]),
              line(17, "Did you have to tell them? [short pause] They'd have been home by now, both of them.",
                   greeting=[booked, alive, is_set("tr_escaped", False)]),
              line(18, "He got away. I saw what you did. Stay off my platform.",
                   greeting=[is_set("tr_escaped"), alive]),
              line(19, "Those boots. [short pause] I put new soles on them on Sunday.", greeting=[is_set("tr_dead")]),
          ], "Yes?")

    def pay(label, *effects):
        return [flag("tr_done"), flag("tr_"+label), reputation(PORTERS, 1), *effects]

    # Choosing tuition reserves the lesson. A physical pull from inside
    # the front vestibule earns the skill and closes the job. Restoring
    # the angle after a trip never pays or plays the pawl sound again.
    place(p, SQUARE, 59, "zone", (-1299, -1219, -8), name="tr_platform", size=[135, 84, 112])
    event(p, "tr_pull", "use", fire("tr_spindle", "Open"), fire("tr_pawl", "PlaySound", delay=.41),
          *pay("lesson", action("skill", name="repair", op="add", value=3)),
          journal("One tooth on the ratchet will hold the whole tram. Repair +3."),
          where=SQUARE, target="tr_rim", needs=[*learning, action("zone", name="tr_platform")])
    event(p, "tr_stuck", "use", journal("The brake wheel won't budge. The tramway crew might know the trick."),
          where=SQUARE, target="tr_rim",
          needs=[is_set("tr_show", False), is_set("tr_done", False), alive, action("zone", name="tr_platform")])
    event(p, "tr_reset", "map_enter", fire("tr_spindle", "Open"),
          where=SQUARE, needs=[is_set("tr_lesson")], once=False)

    # Retire just the invisible use volume. The visible rim must remain
    # on the spindle after a save or a return from another district.
    terminal = [{**away, "or": True}, is_set("tr_dead")]
    event(p, "tr_release_rim", "when", fire("tr_rim", "Kill"), where=SQUARE, needs=terminal)
    event(p, "tr_put_away", "map_enter", fire("tr_rim", "Kill"), where=SQUARE, needs=terminal, once=False)

    # A standing player and a pedestrian cannot pass at the folding
    # seat. Let the player leave the front stair before Pali follows.
    # Latch the departure so looking back inside never recalls him.
    place(p, SQUARE, 60, "zone", (-1328, -1272, -51), name="tr_front", size=[204, 252, 160])
    event(p, "tr_after_you", "when", flag("tr_dismount"), where=SQUARE,
          needs=[away, alive, is_set("tr_go"),
                 action("zone", name="tr_front", **{"not": True}),
                 action("zone", name="tr_platform", **{"not": True})])

    # The first package whose conditions hold wins. Keep the driver out of
    # the aisle once he's finished there. The last pose is on the pavement.
    leg = duty("tr_cross", "Clear the barrier", at=KERB, yaw=180, needs=crossing)
    leg.run = True
    catch = duty("tr_check", "Check the brake", at=CAB, yaw=166,
                 needs=[is_set("tr_step")])
    catch.arrival_gesture = "GestureButton"
    actor(p, PALI, "Pali", PORTERS, "humans/group01/male_03",
          [(SQUARE, 52, HIDE, 168, [is_set("tr_taken", False), alive])], [
              duty("tr_shop", "Look over the headlamp", at=BAY, yaw=117,
                   needs=[is_set("tr_dismount")]),
              duty("tr_leave", "Leave the booth", at=KERB, yaw=174, needs=[is_set("tr_escaped")]),
              duty("tr_dock", "Report to Civil Protection", at=DOCK, yaw=148, needs=[booked]),
              duty("tr_coach", "Show the handbrake", at=SHOW, yaw=-12, needs=[is_set("tr_show")]),
              catch,
              duty("tr_board", "Take the front steps", at=STEP, yaw=90, needs=[*crossing, clear]),
              leg,
              duty("tr_hide", "Stay behind the concrete", at=HIDE, yaw=168),
          ], [
              line(0, "Stay low. I'm wearing another man's number. We get one picture together and you're in it too.",
                   choice("How do we get you across?", 10), choice("Then I'll get out of the way.")),
              line(10, "Get it looking up the other rail. The one on the station side. I'll go on the flash.",
                   choice("All right. Where do we meet?", 11, needs=[fresh, alive], apply=start),
                   choice("Better wait for a gap.")),
              line(11, "Front platform of the red tram. Go round by the chemist. And watch that last step.",
                   greeting=open_choice),
              line(12, "Keep going. I know the way.",
                   greeting=[*crossing, is_set("tr_show", False),
                             {**is_set("tr_cab", False), "or": True}, {**in_cab, "not": True}]),
              line(13, "Feel that? Whole car's resting on one little tooth. Here. I owe you half a shift.",
                   choice("Keep it. Show me how the brake works. [+3 Repair]", 14, needs=at_cab,
                          apply=[flag("tr_show"), journal("Pull the little wheel beside the driver's handle on tram 412.")]),
                   choice("Half will do. [Take 6 tokens]", 15, needs=at_cab,
                          apply=pay("paid", action("money", value=6))),
                   choice("I don't want your pay.", 16, needs=at_cab,
                          apply=pay("gift", reputation(RESIDENTS, 2))),
                   choice("Give me a minute."), greeting=at_cab),
              line(14, "See the little wheel, beside the handle? [short pause] Pull it just an inch. You'll hear the pawl drop. Keep your thumb outside the rim.",
                   greeting=learning),
              line(15, "Six. Still warm from the other fellow's pocket."),
              line(16, "I'll split it with the fellow who lent me his coat."),
              line(17, "One day I'll get the other lamp working.", greeting=[away, is_set("tr_go")]),
              line(18, "They'll want the coat back. [short pause] Tell him I tried.",
                   greeting=[booked, is_set("tr_escaped", False)]),
              line(19, "Get away from me.", greeting=[is_set("tr_escaped")]),
          ], "Go on.")

    def permit():
        return [*release("pass"), fire(EYE, "Disable"),
                journal("One man cleared. The eye will go back on as soon as he's past the post.")]

    from work_register import exchange_register
    exchange_register(p, open_choice, permit)

    actor(p, POST, "Civil Protection", CONTROL, "police",
          [(SQUARE, 53, UNIT, -106, [])],
          [duty("tr_post", "Watch the north rail", at=UNIT, yaw=-106)], [
              line(0, "Market access is suspended. Use the overpass.", choice("Understood.")),
              line(10, "No crossing. Clear the line.",
                   choice("[Rail crews +3] I've got a man on cable detail. Send him back.", 11,
                          needs=[*open_choice, action("rep", faction=PORTERS, op=">=", value=3)], apply=permit()),
                   choice("[Speech 30] The fitter's due at West. You want to sign for the delay?", 11,
                          needs=[*open_choice, action("skill", name="speech", op=">=", value=30)], apply=permit()),
                   choice("The man behind the concrete is using a borrowed number.", 12,
                          needs=open_choice),
                   choice("Leaving."), greeting=open_choice),
              line(11, "Dispatch, suspend scan at Market. One worker cleared for West. [short pause] Make it quick.",
                   greeting=[stamp, is_set("tr_kerb", False), alive]),
              line(12, "Confirm. South side, brown work boots?",
                   choice("That's him. [Turn Pali in]", 13, needs=open_choice,
                          apply=[flag("tr_decided"), flag("tr_report"),
                                 journal("The officer called Pali out. Wait for him at the north kerb.")]),
                   choice("I may have the wrong man.", 14)),
              line(13, "You, behind the block. Step out. Hands in view.",
                   greeting=[booked, is_set("tr_done", False), alive]),
              line(14, "Move along."),
              line(15, "Voluntary contribution logged. Get back on the pavement.",
                   greeting=[is_set("tr_held")]),
              line(16, "Got a good picture of you, citizen. Get away from here.", greeting=[photo]),
              line(17, "Stay off the tracks.", greeting=[stamp, clear]),
              line(18, "Dispatch, visual down at Market. Request service.",
                   greeting=[no_eye, is_set("tr_report", False), is_set("tr_picture", False), is_set("tr_pass", False)]),
          ], "Citizen.", police=True)

    # These three people joined the square after its first playable build.
    # The save loader needs individual death records even on a single BSP.
    for resident in (ILKA, PALI, POST):
        p.npc(resident).actor.shared_vitals = True
