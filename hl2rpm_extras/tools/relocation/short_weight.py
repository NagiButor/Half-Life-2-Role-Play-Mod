"""Short Weight. Both sides of the weighbridge are public.

There is one correction per load. The two normal routes survive the
loss of the people involved. Restoring a save or re-entering a map can
replay physical positions, never a reward or a sound cue.
"""
from story import (INDUSTRIAL, SAVA, DENI, WEIGHT, TICKET, PORTERS, RESIDENTS,
                   action, actor, choice, duty, en, event, fire, flag, give, is_set,
                   journal, line, model, place, reputation, rpgdata, task)


def short_weight(p):
    p.items.append(rpgdata.ItemDef(
        id=TICKET, base="note", category="note", name=en("Weigh ticket 41"),
        desc=en("A carbon copy folded twice. There is writing on the back."),
        text=en("GAS WORKS     DISPATCH 41\nCoke for the railway\n\n"
                "Tare     3,200 kg  (cab)\nGross    4,200 kg\nNet      1,000 kg\n\n"
                "On the back, in a different hand\n\n"
                "One iron tub for the stove on Stair C. Eighty kilos. "
                "Wheel it up after they stamp the copy at the east gate. "
                "Leave the stop on the scale alone.\n\nD."),
        model="models/props_c17/paper01.mdl", weight=0., value=0))
    q = model.Quest(WEIGHT)
    q.title = en("Short Weight")
    q.desc = en("The yard sends a ton of coke to the railway. The scale counts eighty kilos before the lorry rolls on.")
    s = model.Stage()
    s.title = en("Load 41")
    s.desc = en("The crane stands over a blue lorry. The reader at the vehicle gate stamps each load before it leaves.")
    s.objectives = [
        task("docket", "Read the last ticket on the crane by the blue truck.",
             "cond", "sw_board", checks=[is_set("sw_copy")]),
        task("engineer", "Ask Deni at the water tower about the tub.",
             "cond", DENI, optional=True, checks=[is_set("sw_story")]),
        task("stop", "Reset the scale by the train arch or stamp the load at the road barrier.",
             "cond", checks=[is_set("sw_done")]),
    ]
    s.final = True
    q.stages = [s]
    q.xp = 24
    p.quests.append(q)

    start = [flag("sw_open"), action("quest_start", quest=WEIGHT)]
    new, working = is_set("sw_open", False), is_set("sw_open")
    pending = is_set("sw_done", False)
    blank, copied = is_set("sw_copy", False), is_set("sw_copy")
    sent = is_set("sw_sent")
    accepted = [working, pending, copied, is_set("sw_sent", False)]
    dry, wet = is_set("pw_house", False), is_set("pw_house")
    loop = is_set("sw_loop")
    cash, sealed, piped = (is_set("sw_"+x) for x in ("fixed", "sealed", "piped"))
    # The server dispatches use events in file order and can change the conditions
    # for later entries in the same frame. Test the existing copy first.
    event(p, "sw_already", "use", journal("The carbon is in your notes."), where=INDUSTRIAL,
          target="sw_board", needs=accepted, once=False)
    event(p, "sw_copy", "use", flag("sw_copy"), give(TICKET),
          journal("Stair C gets the missing coke. Look for Deni by the tower or decide the load yourself."),
          where=INDUSTRIAL, target="sw_board", needs=[working, pending, blank])
    event(p, "sw_empty", "use", journal("Eighty kilos. The last ticket is under the crane."),
          where=INDUSTRIAL, target="gw_tare", once=False, needs=[working, blank, pending])
    event(p, "sw_gate", "use", journal("Read the ticket under the crane before you stamp it."),
          where=INDUSTRIAL, target="sw_reader", once=False, needs=[blank, pending])
    event(p, "sw_cold", "use", journal("Return from the presses. The wheel is chained."),
          where=INDUSTRIAL, target="sw_valve", once=False, needs=[is_set("sw_loop", False), pending])
    first = (("head", "gw_tare"), ("bill", "sw_board"))
    for key, target in first:
        # Starting from an object or from Sava must give exactly one
        # journal entry. Inspection of the board can be the first event.
        received = [flag("sw_copy"), give(TICKET)] if key == "bill" else []
        msg = ("The back names Stair C. Deni tends the valves at the water tower." if received else
               "Eighty kilos on an empty deck. Look for the ticket by the blue truck.")
        event(p, "sw_new_"+key, "use", *start, *received, journal(msg),
              where=INDUSTRIAL, target=target, needs=[new])

    def finish(tag, switch, note, rail, house):
        return [flag("sw_done"), flag("sw_"+tag), fire("sw_"+switch, "Trigger"),
                fire("sw_spent", "Trigger"), reputation(PORTERS, rail),
                reputation(RESIDENTS, house), journal(note)]

    event(p, "sw_correct", "confirm_use",
          *finish("fixed", "clear", "The railway gets the full load. The boiler at Nine goes cold.", 3, -2),
          where=INDUSTRIAL, target="gw_tare", needs=accepted,
          prompt="Lift the stop? Full wages for the crew. No coke for Stair C.")
    event(p, "sw_stamp", "confirm_use",
          *finish("sealed", "stamp_it", "Ticket stamped. The crew pays for the tub going to Nine.", -3, 3),
          where=INDUSTRIAL, target="sw_reader", needs=accepted,
          prompt="Certify a ton? The crew loses pay. Stair C keeps its heat.")
    # Keep the valve on while Deni walks to the scale. The player can
    # get there first, including if a fight or a physics prop blocks him.
    place(p, INDUSTRIAL, 31, "zone", (-255, -1176, -6), name="sw_head", size=[74, 72, 126])
    event(p, "sw_return", "confirm_use", flag("sw_sent"), fire("sw_run", "Trigger"),
          journal("Follow Deni to the scale. You can lift the stop yourself if you get there first."),
          where=INDUSTRIAL, target="sw_valve", needs=[*accepted, wet, loop, action("alive", target=DENI)],
          prompt="Open the return? Deni resets the scale. The house gets heat while the presses run.")
    event(p, "sw_warm", "map_enter", fire("sw_run_state", "Trigger"),
          where=INDUSTRIAL, needs=[sent, pending], once=False)
    result = finish("piped", "press", "Hot water from the presses feeds Nine. The empty scale reads zero.", 1, 2)
    event(p, "sw_there", "when", flag("sw_by_deni"), *result, where=INDUSTRIAL,
          needs=[sent, pending, action("npc_zone", name="sw_head", target=DENI, at_post=1.2)])
    event(p, "sw_self", "use", flag("sw_envelope"), *result, where=INDUSTRIAL, target="gw_tare", needs=[sent, pending])
    event(p, "sw_lost", "use", journal("You'll need Deni to bleed the line. The scale and the stamp still work."),
          where=INDUSTRIAL, target="sw_valve", once=False,
          needs=[pending, loop, action("alive", target=DENI, **{"not": True})])
    # On a fresh BSP, restore the end state quietly. Never replay a
    # confirmation, pulse the steam jet or apply the wage change twice.
    for outcome, relay in (("fixed", "clear"), ("sealed", "stamp_it"), ("piped", "press")):
        event(p, "sw_restore_"+outcome, "map_enter", fire("sw_spent", "Trigger"),
              fire("sw_"+relay+"_state", "Trigger"), where=INDUSTRIAL, once=False,
              needs=[is_set("sw_"+outcome)])

    def pick():
        return choice("I'll check the ticket.", 13, needs=[blank])

    def cost():
        return choice("Why charge the crew?", 12)

    def answer():
        return choice("Eighty. With nothing on it.", 10, needs=[new], apply=start)

    actor(p, SAVA, "Sava", PORTERS, "puntleycmb/workernpc",
          [(INDUSTRIAL, 14, (-151, -1105, 4), -123, [])],
          [duty("sw_weigh", "Check the empty weight", yaw=-123)], [
              line(0, "Mind stepping off the plate? [short pause] Thanks. Can you read me the number on there?",
                   answer(), choice("One sixty.", 11, needs=[new]),
                   choice("I've seen the docket.", 21, needs=accepted), choice("I'm in a hurry.")),
              line(10, "Eighty kilos. No truck, no load. [short pause] They stop at a ton on the dial and the railway gets nine twenty. Guess who pays for the rest.",
                   cost(), choice("Don't you weigh the truck empty?", 14), pick(), choice("I'll leave it.")),
              line(11, "That's you. Get off. [short pause] There. See where it stops?",
                   answer(), choice("I'll check.")),
              line(12, "Our crew. Two days out of every pay packet. I'm tired of explaining that one at home.",
                   choice("Who's writing the tickets?", 13), choice("Sorry to hear that.")),
              line(13, "There's a board on the crane. Look at the back of the last ticket. Then ask the man up by the water tower."),
              line(14, "Tare's painted on the lorry. They haven't run it across empty since they put that gate in.",
                   cost(), pick(), choice("Thanks.")),
              line(15, "Hold on. [short pause] Someone's moved the stop. I can see the red zero from here.",
                   choice("Put the next truck through.", 17,
                          needs=[cash, is_set("sw_envelope", False)],
                          apply=[flag("sw_envelope"), action("money", value=12)]),
                   choice("Keep the money.", 19, apply=[flag("sw_envelope")]),
                   greeting=[cash, is_set("sw_envelope", False)]),
              line(16, "If that's your signature on the gate copy, I'd give the goods platform a miss for a while.", greeting=[sealed]),
              line(17, "Go on. That's what they took off me last Friday."),
              line(18, "Your friend at the valves came over and fixed it himself. Didn't know he had the key.", greeting=[piped, is_set("sw_by_deni")]),
              line(19, "First full envelope in six weeks. I opened it twice.", greeting=[is_set("sw_envelope")]),
              line(20, "I thought you said you'd have a look at that truck.",
                   choice("How much are we short?", 10), pick(), choice("Not yet."),
                   greeting=[working, blank, pending]),
              line(21, "You can lift the stop right here. Or stamp the ticket on the gate reader, if you're happy to dock us another day.",
                   cost(), choice("I need time."), greeting=accepted),
              line(22, "Where's he going with that spanner? [short pause] Oh. About time.", greeting=[sent, pending]),
          ], "Back for a second opinion?")

    def steam():
        return choice("What about the pipe behind you?", 14)

    def letter():
        return choice("The ticket says a tub. What tub?", 10, needs=accepted)

    def stamp():
        return choice("How do I leave you the coke?", 13)

    def with_you():
        return choice("How many people in that stairwell?", 11)

    def short():
        return choice("The railway takes this out of people's wages.", 12)

    def agree():
        return [flag("sw_loop"), fire("sw_unlock", "Trigger"),
                journal("Turn the wheel on the right of the valve platform to feed the house.")]

    event(p, "sw_promise", "map_enter", fire("sw_unlock", "Trigger"),
          where=INDUSTRIAL, needs=[loop, pending, is_set("sw_sent", False)], once=False)

    reset = duty("sw_back", "Reset the scale at the train arch", at=(-257, -1174, 3), yaw=90,
                 needs=[sent, pending])
    reset.arrival_gesture = "GestureButton"
    # Deni is a tenant tending the return for his own stairwell. The
    # shift worker at the scale is employed by the works, Deni isn't.
    actor(p, DENI, "Deni", RESIDENTS, "humans/group02/male_01",
          [(INDUSTRIAL, 15, (112, 914, 43), -42, [])],
          [reset, duty("sw_watch", "Watch the return from the presses", at=(112, 914, 43), yaw=-42)], [
              line(0, "Watch your sleeves there. If that coupling goes, the steam'll go straight through them.",
                   choice("The scale's out by eighty kilos.", 22, needs=[blank]), letter(),
                   choice("I'll be careful.")),
              line(10, "Eighty kilos. [short pause] One iron tub, full to the rim. That little bit keeps a whole stairwell warm.",
                   with_you(), short(), steam(), stamp(), choice("I need to think."),
                   apply=[flag("sw_story")], greeting=[*accepted, is_set("sw_loop", False)]),
              line(11, "Canal Nine. My daughter sleeps in the kitchen up there. They lay two doors across the tables, once the bowls are washed.",
                   short(), steam(), stamp(), choice("I see.")),
              line(12, "I know what they lose. My son works the points. [short pause] He won't sit down with me any more.",
                   steam(), stamp(), choice("I'm going to reset the scale.")),
              line(13, "Put the ticket through the reader by the barrier. The driver leaves the tub. You can tell the girl upstairs the heat's staying on."),
              line(14, "See that pipe? It used to carry waste heat from the presses. All the way down to Nine.",
                   choice("Could we run it again?", 15, needs=[dry]),
                   choice("There's water in the house main. Who can open this?", 16, needs=[wet]),
                   choice("I'll leave it.")),
              line(15, "I'd boil the return dry. We'll need water up the house riser before I can put any heat through.",
                   choice("I'll see about the pumps.", apply=[flag("pw_asked")]), stamp(), choice("No deal.")),
              line(16, "Nobody in the wash house will let me touch it. Last time we tried, the lid came off a copper.",
                   choice("[Linen door] Nelli trusts me. Let me help.", 17,
                          needs=[wet, is_set("gw_patch")], apply=agree()),
                   choice("[Speech 40] We bleed it here first. She'll never feel the pressure.", 17,
                          needs=[wet, is_set("gw_patch", False),
                                 action("skill", name="speech", op=">=", value=40)], apply=agree()),
                   choice("I'll speak to the woman under the clock."), stamp()),
              line(17, "Right. [short pause] Get the wheel on your right as you come up the steps. Hold it open and I'll go put the scale back."),
              line(18, "If you're going to do it, do it before I change my mind.",
                   choice("Which wheel?", 17), stamp(), choice("I'm getting to it."),
                   greeting=[*accepted, loop]),
              line(19, "Go tell her the freight train's on time. That should keep her warm.", greeting=[cash]),
              line(20, "They've taken a tub up there already. I saw her waving from the back.", greeting=[sealed]),
              line(21, "You can hear the presses through the radiator now. [short pause] Just like when she was little.", greeting=[piped]),
              line(22, "Look under the crane. The driver left the sheet on the upright."),
              line(23, "I'll take care of the scale. If you get there first, lift the brass stop.", greeting=[sent, pending]),
          ], "Easy on the steps. Those aren't dry.")
