"""A place in the housing queue can be kept, given up or sold."""
from story import (STATION, JUDIT, VIKTOR, QUEUE, SHIFT_CARD, CALL_SLIP,
                   RESIDENTS, PORTERS, action, actor, carrying, choice, duty, en,
                   event, fire, flag, give, is_set, journal, line, model, place,
                   reputation, rpgdata, take, task)


def queue_scene(p):
    for item, name, desc, body in (
        (SHIFT_CARD, "Judit's time card", "A night worker's proof of employment.",
         "MUNICIPAL GAS WORKS\nSIPOS, J.   /   WASH FLOOR   /   NIGHTS\n"
         "IN   19.58   OUT   06.13\nIN   19.56   OUT   06.22\nIN   19.59   OUT   06.10\n\n"
         "On the back, in pencil\nIf you come in late, leave the blanket folded over the chair.  M."),
        (CALL_SLIP, "Relief call", "Travel on the gasworks train.",
         "RELIEF   /   WASH FLOOR\nOne bearer. Return travel included.\n\n"
         "West Station, goods line. Board at the yellow step on the first van behind the engine.\n"
         "Departures every two hours from 00.20. Return from the works every two hours from 01.20.\n"
         "Journey time 17 minutes. Keep for inspection.")):
        p.items.append(rpgdata.ItemDef(id=item, base="note", category="note", name=en(name),
                       desc=en(desc), text=en(body), weight=0., value=0, quest=True,
                       model="models/props_c17/paper01.mdl"))

    q = model.Quest(QUEUE)
    q.title = en("Who's Last?")
    q.desc = en("Judit shares a bed with a day worker. The housing clerk wants proof they work opposite shifts.")
    s = model.Stage()
    s.title = en("The queue")
    s.desc = en("Her time card is in the brown case under the phones. If she goes herself, "
                "I need to stand by the closed shutter marked 3 until she gets back.")
    s.objectives = [
        task("claim", "See who keeps the place by Window Three.", "cond", JUDIT,
             checks=[is_set("wq_done")]),
        task("offer", "Hear Viktor out while Judit is away.", "talk", VIKTOR, optional=True),
    ]
    s.final = True
    q.stages = [s]
    q.fail_on_kill = [JUDIT]
    q.xp = 10
    p.quests.append(q)

    # Keep the player clear of the approach to Window Two. The NPC's
    # return is tested separately so departure cannot satisfy both legs.
    place(p, STATION, 31, "zone", (411, -962, 0), name="wq_line", size=[260, 196, 130])
    place(p, STATION, 32, "zone", (-465, -1060, 0), name="wq_phone", size=[109, 90, 130])
    place(p, STATION, 33, "zone", (427, -913, 0), name="wq_back", size=[190, 116, 130])
    agreed = is_set("wq_stand")
    walking = is_set("wq_go")
    lost = is_set("wq_lost")
    cut = is_set("wq_sold")
    got = is_set("wq_got")
    back = is_set("wq_return")
    waiting = [agreed, is_set("wq_go", False)]
    away = [walking, is_set("wq_return", False)]
    safe = is_set("wq_lost", False)
    open_turn = [*away, safe, action("alive", target=JUDIT)]
    paid = is_set("wq_won")
    pending = is_set("wq_done", False)
    own_run = is_set("wq_fetch")

    from shift_case import FIXED, RESET, USABLE
    closed = is_set("wq_open",False)

    def tray(flags, delay=0):
        # A locked button still advertises Use over the time card.
        return fire("wq_bag","AddOutput",f"spawnflags {flags}",delay=delay)

    def inspect(take_card):
        # The sequence drives both catches and hides the paper during
        # the hold. Commit ownership on use so a save cannot copy it.
        return (flag("wq_open"), tray(FIXED),
                fire("ws_left_case","SetAnimation","fetch" if take_card else "check"),
                tray(USABLE, RESET), action("flag",name="wq_open",value=0,delay=RESET))

    event(p, "wq_ready", "map_enter", tray(USABLE), where=STATION, needs=[closed], once=False)
    event(p, "wq_put_away", "map_leave", tray(USABLE), action("flag",name="wq_open",value=0),
          where=STATION, needs=[is_set("wq_open")], once=False)
    event(p, "wq_papers", "map_enter", fire("ws_left_case","SetBodyGroup","0"),
          where=STATION, needs=[{**got,"or":True}, is_set("wq_picked")], once=False)

    def forfeit():
        return [flag("wq_lost"), flag("wq_done")]

    event(p, "wq_watch", "when", flag("wq_go"), journal("Stay by the shutter marked 3 until Judit gets back."),
          where=STATION, needs=[*waiting, action("zone", name="wq_line"), action("alive", target=JUDIT)])
    event(p, "wq_take", "when", flag("wq_got"), *inspect(True),
          where=STATION, needs=[walking, closed, is_set("wq_got",False),
                                action("npc_zone", name="wq_phone", target=JUDIT, at_post=.24)])
    event(p, "wq_home", "when", flag("wq_return"), where=STATION,
          needs=[got, closed, action("npc_zone", name="wq_back", target=JUDIT)])
    event(p, "wq_kept", "when", journal("Judit is back. Speak to her by Window Three."),
          where=STATION, needs=[back, safe])
    # Reloading a save while guarding must not count as leaving. A real
    # level transfer does, even when a cutscene takes us out of the hall.
    event(p, "wq_left", "when", *forfeit(), journal("You left the queue. Judit lost her place."),
          where=STATION, needs=[*open_turn, action("zone", name="wq_line", **{"not": True})])
    event(p, "wq_gone", "map_leave", *forfeit(), where=STATION, needs=open_turn)
    # Test the empty case before handing over the card on the same use.
    event(p, "wq_empty", "use", *inspect(False), journal("A pair of wool socks. Nothing else."),
          where=STATION, target="wq_bag", needs=[own_run, closed, is_set("wq_picked")], once=False)
    event(p, "wq_find", "use", give(SHIFT_CARD), flag("wq_picked"), *inspect(True),
          journal("The card is punched for three nights. Take it back to Judit."),
          where=STATION, target="wq_bag", needs=[own_run, pending, closed, is_set("wq_picked",False), action("alive", target=JUDIT)])
    event(p, "wq_closed", "use", journal("J. Sipos. Both clasps are down."),
          where=STATION, target="wq_bag", needs=[is_set("wq_fetch", False), is_set("wq_got", False)],
          once=False)
    event(p, "wq_spent", "use", *inspect(False), journal("A pair of wool socks. Nothing else."),
          where=STATION, target="wq_bag", needs=[got,closed], once=False)

    def accept(route):
        return [flag("wq_start"), flag(route), action("quest_start", quest=QUEUE)]

    def settle():
        return [flag("wq_won"), flag("wq_done"), flag("ws_relief"), give(CALL_SLIP),
                reputation(RESIDENTS, 2), reputation(PORTERS, 1), fire("ws_parcel_gate", "Open")]

    event(p, "wq_gate", "map_enter", fire("ws_parcel_gate", "Open"), where=STATION,
          needs=[is_set("ws_relief")], once=False)

    def show_way():
        return choice("Where do I board?", 18, needs=[paid])

    actor(p, JUDIT, "Judit Sipos", RESIDENTS, "humans/group02/female_02",
          [(STATION, 14, (486, -913, 4), 178, [])], [
              duty("jq_call", "Collect the time card", at=(-464, -1068, 4), yaw=-90,
                   needs=[walking, is_set("wq_return", False),
                          {**is_set("wq_got", False),"or":True}, is_set("wq_open")]),
              duty("jq_back", "Come back past the pillars", at=(438, -914, 4), yaw=-27,
                   needs=[got, is_set("wq_return", False)]),
              duty("jq_wait", "Go to the back of the queue", at=(316, -928, 4), yaw=8, needs=[lost]),
              duty("jq_first", "Wait by the side of the ledge", at=(494, -893, 4), yaw=48, needs=[paid]),
              duty("jq_line", "Watch the queue at the shutter", yaw=178),
          ], [
              line(0, "You saw me standing here, didn't you? [short pause] He's already tried to get in front of me once.",
                   choice("What's the queue for?", 10, needs=[is_set("wq_start", False)]),
                   choice("I'll keep an eye on him.", 11, needs=[is_set("wq_start", False)]),
                   choice("I was just passing.")),
              line(10, "I'm on nights at the gasworks. They gave my bed to a man on days. [short pause] Fine by me. Only now they want proof I work there.", choice("Don't you clock in?", 11),
                   choice("I need to speak to the clerk.")),
              line(11, "My time card's in the little case by the phones. I put it down to make a call. [short pause] Can you stand here a minute?",
                   choice("I'll hold your place.", 12, needs=[is_set("wq_start", False)], apply=accept("wq_stand")),
                   choice("Stay here. I'll get the card.", 13, needs=[is_set("wq_start", False)],
                          apply=accept("wq_fetch")),
                   choice("I can't.")),
              line(12, "Right here, by the closed window. Number three. [short pause] If he asks, you're behind me."),
              line(13, "By the phones, across the hall. The little brown case. Just the card, please."),
              line(14, "You've got it? [short pause] You even closed the case. Here, have this. They're a pair of hands short on the wash floor.", show_way(), choice("Thanks.")),
              line(15, "He paid you for it? [short pause] Was it enough for a bed? Because that's what it cost me.", greeting=[cut, back]),
              line(16, "You said you'd stay. [short pause] Well, at least I've got my card.", greeting=[lost, back, is_set("wq_sold", False)]),
              line(17, "He let you stay? [short pause] Well, now I owe you one. Here, this'll get you on the works train.", show_way(), choice("We're even.")),
              line(18, "Take it past control, out to the goods engine. Follow the track to the first van. [short pause] Look for the yellow step."),
              line(19, "Wait till you're standing by number three. Then I'll go.", greeting=waiting),
              line(20, "Little brown case. On the floor, by the telephones.",
                   choice("Here. Three nights in a row.", 14, needs=[carrying(SHIFT_CARD), pending],
                          apply=[take(SHIFT_CARD), *settle()]),
                   choice("I'll be back."), greeting=[own_run, pending]),
              line(21, "I could sleep standing up. [short pause] I probably will.",
                   choice("Still your turn. He didn't get past me.", 17,
                          needs=[back, safe, pending], apply=settle()), choice("Take it easy."),
                   greeting=[back, safe, pending]),
              line(22, "It's a spare call slip. Show it at the yellow step. Ask for the wash floor when you get there.", show_way(), choice("See you around."),
                   greeting=[paid, is_set("gw_arrived", False)]),
              line(23, "Back already? They still making you wash your boots on the way out?", show_way(), choice("Nothing gets past you."),
                   greeting=[paid, is_set("gw_arrived")]),
              line(24, "Just coming back. Give me a second.", greeting=away),
          ], "Yes?")

    actor(p, VIKTOR, "Viktor Balog", RESIDENTS, "humans/group01/male_03",
          [(STATION, 15, (366, -921, 4), 13, [])], [
              duty("vq_cut", "Claim the front of the queue", at=(494, -891, 4), yaw=54, needs=[lost]),
              duty("vq_holder", "Ask about the place", at=(378, -918, 4), yaw=-25, needs=open_turn),
              duty("vq_last", "Keep an eye on the clerk", yaw=13),
          ], [
              line(0, "There's an end to this queue. [short pause] You're standing at it.", choice("You here for housing too?", 12),
                   choice("Do you know of any work?", 13), choice("I'll wait.")),
              line(10, "Oh, come on. [short pause] She left. That makes me next, doesn't it?", choice("I'm holding her place.", 11, needs=open_turn),
                   choice("Look behind you.", 19, needs=[back, safe]),
                   choice("Why the hurry?", 12),
                   choice("Just wait."), greeting=[*open_turn, is_set("wq_declined", False)]),
              line(11, "Six tokens. If she asks, I was here first.",
                   choice("[Take 6 tokens] You were here first.", 14, needs=open_turn,
                          apply=[*forfeit(), flag("wq_sold"), action("money", value=6), reputation(RESIDENTS, -2)]),
                   choice("No. Get back in line.", 15, needs=open_turn, apply=[flag("wq_declined")]),
                   choice("Look behind you.", 19, needs=[back, safe]),
                   choice("Forget it.")),
              line(12, "They sealed my flat eleven months ago. This morning a man comes round to collect for the heating.",
                   choice("What's my place worth to you?", 11, needs=open_turn),
                   choice("Any work going?", 13), choice("Sounds about right.")),
              line(13, "You didn't hear this from me. There's a man by the goods engine. He's always short of hands."),
              line(14, "Keep your voice down. [short pause] Six. Count them."),
              line(15, "All right. You stand there. I'll be here when she comes back.", greeting=[*open_turn, is_set("wq_declined")]),
              line(16, "I told her you walked off. [short pause] What did you expect?", choice("Do you know of any work?", 13), choice("Goodbye."),
                   greeting=[lost, is_set("wq_sold", False)]),
              line(17, "I got a receipt. For a flat I can't get into.", choice("Any work going?", 13), choice("Enjoy the heating."),
                   greeting=[cut]),
              line(18, "You should've taken the six. [short pause] She'd have done the same to you.", greeting=[back, safe, is_set("wq_declined")]),
              line(19, "Too late. [short pause] There she is."),
          ], "What is it?")
