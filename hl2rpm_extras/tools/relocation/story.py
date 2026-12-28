"""The opening of Relocation. Authoring source for the HL2RPM Creation Kit.

Map geometry has no power to award the ticket twice. Durable choices go
through the RPG system, local objects use Hammer I/O. Only the holder of
the original slip can accept the ordinary berth at the checkpoint.
"""
from __future__ import annotations

from pathlib import Path
import sys

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE.parent / "dialog_editor"))
from dlgedit import model, rpgchar, rpgdata
from dlgedit.worlddata import Faction, MapLayer, Package, Ref

STATION = "c27_station"
LUGGAGE = "c27_luggage"
SQUARE = "c27_square"
LEV = "c27_lev"
BELA = "c27_bela"
RUN = "c27_cart"
BOOK = "c27_book"
RECEIPT = "c27_receipt"
PAY = "c27_meal"
MIRA = "c27_mira"
IVO = "c27_ivo"
WARD = "c27_guard"
ZORA = "c27_zora"
BUNK = "c27_bunk"
STUB = "c27_stub"
HOUSING = "c27_allocation"
SLIP = "c27_slip617"
COPY = "c27_sheet"
PASS = "c27_cartpass"
QUEST = "c27_berth"
BLUE = "c27_carbon"
RESIDENTS = "c27_tenants"
PORTERS = "c27_porters"
CONTROL = "c27_control"


def en(text):
    return {"english": text.replace("[short pause] ", "")}


def action(kind, **values):
    return dict(type=kind, **values)


def flag(name):
    return action("flag", name=name, value=1)


def is_set(name, yes=True):
    cond = dict(type="flag", name=name)
    if not yes:
        cond["not"] = True
    return cond


def carrying(item, yes=True):
    return dict(type="item", item=item, op=">=" if yes else "==", value=int(yes))


def give(item):
    return action("give", item=item, count=1)


def take(item):
    return action("take", item=item, count=1)


def reputation(faction, n):
    return action("rep", faction=faction, value=n)


def fire(target, command, value="", delay=0):
    return action("fire", target=target, input=command, value=value, delay=delay)


def choice(text, to=-1, *, needs=(), apply=()):
    option = model.Option()
    option.text = en(text)
    option.next = to
    option.close = to < 0
    option.conditions = list(needs)
    option.actions = list(apply)
    return option


def line(i, words, *options, apply=(), greeting=()):
    n = model.Node(i)
    n.line = en(words)
    n.pos = [float(470*(i//10 + 1)), float(460*(i % 10))]
    n.greeting = list(greeting)
    n.options = list(options)
    n.actions = list(apply)
    n.end = not bool(options)
    return n


def event(p, key, on, *actions, where="", target="", needs=(), once=True):
    e = model.Event(key)
    e.on = on
    e.map = where
    e.target = target
    e.once = once
    e.conditions = list(needs)
    e.actions = list(actions)
    p.events.append(e)


def place(p, cell, rid, ref_type, xyz, yaw=0, **values):
    layer = p.maps.setdefault(cell, MapLayer(cell))
    ref = Ref(rid, ref_type, xyz)
    ref.angles = [0.0, float(yaw), 0.0]
    for key, val in values.items():
        if not hasattr(ref, key):
            raise KeyError(key)
        setattr(ref, key, val)
    layer.refs.append(ref)
    return ref


def duty(key, title, *, at=None, yaw=None, needs=()):
    pk = Package("guard")
    pk.uid = key
    pk.name = title
    pk.start, pk.duration = 0., 24.
    pk.conditions = list(needs)
    pk.yaw = yaw
    if at is not None:
        pk.location, pk.point = "point", list(at)
    return pk


def actor(p, tid, name, faction, mdl, positions, routine, lines, returning, *, police=False):
    n = model.NPC(tid)
    n.display_name = en(name)
    n.nodes = lines
    n.returning.line = en(returning)
    n.returning.next = 0
    n.actor.classname = "npc_metropolice" if police else "npc_citizen"
    n.actor.model = "models/"+mdl+".mdl"
    n.actor.faction = faction
    n.actor.packages = routine
    n.actor.stock_speech = "none"
    n.actor.yield_player = 0
    n.actor.pickup_weapons = 0
    n.actor.weapon_law = 0
    if police:
        n.actor.weapon = "weapon_stunstick"
        n.actor.aggression = 0
    p.npcs.append(n)
    for cell, i, pos, yaw, needs in positions:
        place(p, cell, i, "npc", pos, yaw, npc=tid, conditions=needs)
    return n


def ledger(p):
    for fid, title in ((RESIDENTS, "Canal tenants"), (PORTERS, "Rail crews"),
                       (CONTROL, "Civil Protection")):
        fac = Faction(fid)
        fac.name = en(title)
        fac.player = "neutral" if fid == CONTROL else "friend"
        fac.relations = {f: "neutral" for f in (RESIDENTS, PORTERS, CONTROL) if f != fid}
        p.factions.append(fac)
    for item, label, desc, body, model_name in (
        (SLIP, "Transfer slip 617", "A fresh ticket with two torn edges.",
         "WEST TERMINAL    07.16\nRESIDENT TRANSFER     617\n\n"
         "Present at control for allocation of one bunk and a meal.\n"
         "Retain both halves until instructed.\n\nThe back is stained blue.",
         "props_c17/paper01"),
        (COPY, "Blue carbon sheet", "Two impressions lie on top of each other.",
         "07.16    RESIDENT TRANSFER    617\n"
         "07.16    RESIDENT TRANSFER    617\n\n"
         "A note in the margin reads, 'Roll jammed. Started it again. One hand short on the evening mail. "
         "Clear a name through parcels before the count.'\n\nI. Varga",
         "props_lab/clipboard"),
        (BUNK, "Canal Nine key tag", "Lower bunk, stair C. The porter has the key.",
         "WEST TERMINAL    617\nCANAL 9    C    LOWER\n\n"
         "The duty porter will admit the bearer on presentation of this tag.\n"
         "Lending this tag voids the allocation.\n\n"
         "On the back someone has scratched, 'Push in, then turn.'", "props_c17/paper01"),
        (STUB, "Blue meal stub", "Valid for one hot meal.",
         "CANTEEN    9\nOne portion. Return your bowl.\n\nThe date has been corrected in pencil.",
         "props_c17/paper01"),
        (PASS, "Evening mail chit", "A shift on the platform in place of a bed.",
         "HAND CART    3\nWest parcels to the pump house.\n"
         "Report to the loading foreman before the evening count.\n\n"
         "A fresh thumbprint covers the name of the previous carrier.",
         "props_c17/paper01")):
        p.items.append(rpgdata.ItemDef(id=item, base="note", category="note", name=en(label),
                                       desc=en(desc), text=en(body), weight=0., value=0,
                                       model="models/"+model_name+".mdl", quest=True))


def task(key, text, kind, target="", *, optional=False, checks=()):
    obj = model.Objective(key)
    obj.text = en(text)
    obj.type = kind
    obj.target = target
    obj.marker = bool(target)
    obj.optional = optional
    obj.conditions = list(checks)
    return obj


def arrival(p):
    q = model.Quest(QUEST)
    q.title = en("One Bed Short")
    q.desc = en("My slip entitles me to a bunk and a meal in City 27. I have to get past the checkpoint.")
    s = model.Stage()
    s.title = en("West Station")
    s.desc = en("The main gate leads to the ticket hall. The old station has other ways through.")
    s.objectives = [
        task("through", "Reach the ticket hall beyond control.", "cond", checks=[is_set("ws_through")]),
        task("meet", "Compare slips with the passenger by the train.", "talk", MIRA, optional=True),
        task("desk", "Ask the porter about the transfer roll.", "talk", IVO, optional=True),
    ]
    s.final = True
    q.stages = [s]
    q.xp = 35
    p.quests.append(q)
    event(p, "ws_arrival", "map_enter", give(SLIP), action("quest_start", quest=QUEST),
          where=STATION)
    place(p, STATION, 30, "zone", (0, -916, 0), name="ws_hall", size=[1116, 445, 156],
          display_name=en("Ticket hall"))
    event(p, "ws_crossed", "zone_enter", flag("ws_through"), flag("ws_settled"), where=STATION, target="ws_hall")
    # Reaching the hall unregistered leaves the main gate closed but does
    # not block exploration. Its slip cannot be cashed in again later.
    event(p, "ws_unlisted", "when", flag("ws_unlisted"),
          needs=[is_set("ws_through"), is_set("ws_cleared", False)])
    # If we left by the gallery without a chit she can still show the
    # paired slips at control. The door is not an award for walking away.
    event(p, "ws_slips", "when", fire("ws_control_gate", "Open"),
          needs=[is_set("ws_unlisted"), is_set("ws_given")], where=STATION)
    event(p, "ws_honour", "when", flag("ws_mira_safe"), reputation(RESIDENTS, 2),
          needs=[is_set("ws_through"), is_set("ws_given"), is_set("ws_reported", False),
                 action("npc_zone", name="ws_hall", target=MIRA)], where=STATION)
    event(p, "ws_left_behind", "when", flag("ws_mira_held"),
          needs=[is_set("ws_through"), is_set("ws_given", False)])
    event(p, "ws_evening_call", "map_enter", fire("ws_pa_work", "PlaySound", delay=2.5),
          where=STATION, needs=[carrying(PASS)])
    event(p, "ws_way_back", "map_enter", fire("ws_parcel_gate", "Open"),
          where=STATION, needs=[is_set("ws_shift")], once=False)


def carbon(p):
    q = model.Quest(BLUE)
    q.title = en("Carbon Copy")
    q.desc = en("A porter can put me on the evening mail. The pay is a way past control.")
    fetch = model.Stage()
    fetch.title = en("The mail office")
    fetch.desc = en("Beyond the little gate, the first door on the right leads to the office. "
                    "Ivo wants the top blue sheet under the desk lamp.")
    fetch.objectives = [
        task("sheet", "Take the top sheet from the desk in the mail office.", "cond",
             "lg_counterfoil", checks=[carrying(COPY)]),
    ]
    delivery = model.Stage()
    delivery.title = en("Two identical entries")
    delivery.desc = en("The same number was printed twice. Ivo needs this sheet before the count.")
    delivery.objectives = [
        task("chit", "Give Ivo the sheet in exchange for a mail chit.", "cond", IVO,
             checks=[is_set("ws_working")]),
    ]
    delivery.final = True
    q.stages = [fetch, delivery]
    q.fail_on_kill = [IVO]
    q.fail_conditions = [is_set("ws_settled"), is_set("ws_working", False)]
    p.quests.append(q)
    # The office can also be reached via the conveyor or the back door.
    event(p, "lg_found", "when", flag("ws_sent"), action("quest_start", quest=BLUE),
          needs=[is_set("ws_sent", False), is_set("ws_settled", False), carrying(COPY),
                 is_set("ws_working", False), action("alive", target=IVO)], where=LUGGAGE)


def passenger(p):
    # On both valid routes she can keep walking to the exit if the
    # player crosses first. The server measures her remaining path only
    # when the station actually unloads. Walking back may cancel it.
    event(p, "ws_follow", "map_leave", action("depart", target=MIRA, value=72),
          where=STATION, target=SQUARE, once=False,
          needs=[is_set("ws_through"), {**is_set("ws_given"), "or": True}, is_set("ws_amended"),
                 is_set("sq_lost", False), is_set("sq_passed", False), action("alive", target=MIRA)])
    # The berth can already have been credited in the hall. Respect both
    # amounts and do not award the same reputation again in the street.
    outside = action("map", value=SQUARE)
    reached = action("arrived", target=MIRA)
    event(p, "sq_pass", "when", flag("sq_passed"), where=SQUARE,
          needs=[reached, action("alive", target=MIRA)])
    for name, earlier, reward in (("sq_pair", "ws_given", 2), ("sq_amend", "ws_amended", 3)):
        event(p, name, "when", flag("ws_mira_safe"), reputation(RESIDENTS, reward),
              where=SQUARE, needs=[is_set("sq_passed"), is_set(earlier), is_set("ws_mira_safe", False),
                                   is_set("sq_lost", False)])
    place(p, SQUARE, 34, "zone", (-504, -186, -50), name="sq_rail", size=[146, 140, 126])
    event(p, "sq_cross", "when", flag("sq_arrived"), where=SQUARE,
          needs=[is_set("ws_mira_safe"), is_set("sq_lost", False),
                 action("npc_zone", name="sq_rail", target=MIRA)])
    event(p, "sq_lost", "kill", flag("sq_lost"), target=MIRA)

    def handover():
        return choice("Here. Give them my half as well. I'll find my own way out.", 12,
                      needs=[carrying(SLIP), is_set("ws_settled", False)],
                      apply=[take(SLIP), flag("ws_given"), reputation(RESIDENTS, 2)])
    actor(p, MIRA, "Mira", RESIDENTS, "humans/group01/female_04",
          [(STATION, 10, (-218, -68, 4), 143, [is_set("sq_passed", False), is_set("sq_arrived", False)]),
           (SQUARE, 10, (35, 1004, 4), -90, [{**reached, "or": True}, is_set("sq_arrived"),
                                            is_set("sq_lost", False)])], [
              duty("m_paper", "Look for Lev by the customer rail", at=(-505, -193, -38), yaw=46, needs=[outside]),
              duty("m_amend", "Answer the corrected allocation", at=(-345, -860, 4), yaw=20,
                   needs=[is_set("ws_amended")]),
              duty("m_cross", "Wait in the ticket hall", at=(-345, -860, 4), yaw=20,
                   needs=[is_set("ws_given"), is_set("ws_through")]),
              duty("m_line", "Wait beside control", at=(-186, -268, 5), yaw=-65,
                   needs=[is_set("ws_given")]),
              duty("m_hold", "Wait at the shutter", at=(-475, -306, 5), yaw=-110,
                   needs=[is_set("ws_reported")]),
              duty("m_return", "Wait for the return train", at=(-461, 319, 4), yaw=-14,
                   needs=[is_set("ws_mira_held")]),
              duty("m_train", "Check the next passenger", yaw=143),
          ], [
              line(0, "Hey, can I see the number on your slip? Six one seven? I thought so. Look at mine.",
                   choice("Suppose I go first?", 10, needs=[carrying(SLIP), is_set("ws_settled", False)]),
                   choice("Who's waiting for you?", 11,
                          needs=[is_set("ws_reported", False), is_set("ws_sock", False)]),
                   handover(),
                   choice("Where did you get yours?", 13, needs=[is_set("ws_settled", False)]),
                   choice("I'm on the mail crew. You're clear to go.", 14,
                          needs=[is_set("ws_given"), is_set("ws_working"), is_set("ws_mira_safe", False)]),
                   choice("I have to go."),
                   apply=[flag("ws_compared")]),
              line(10, "They punch a hole in yours, that's it. Mine goes in the bin and I go back on the train.",
                   choice("Why do you need to stay here?", 11),
                   choice("Let's start with the man who gave them out.", 13),
                   handover(), choice("I need that bed.")),
              line(11, "My brother. He ties a white sock to the railings so I can find him in a crowd. "
                       "Last time it was my good one.",
                   handover(), choice("I'll look for it."), apply=[flag("ws_sock")]),
              line(12, "Are you sure? [short pause] Here, write this down. The old newspaper kiosk. "
                       "If my brother's there, tell him Mira got off the train.",
                   apply=[flag("ws_sock")]),
              line(13, "See the blue doors on platform one? Ask for Ivo. He's the one with the ink on his fingers.",
                   apply=[flag("ws_ask_ivo")]),
              line(14, "He put you on the carts? Mind the slope by the canal. My brother lost two teeth that way."),
              line(15, "See the little kiosk across the street? That's where I'll wait. "
                       "If you get a bed tonight, bolt the door.",
                   greeting=[is_set("ws_mira_safe"), is_set("sq_arrived", False)]),
              line(16, "You told him? I showed you because I thought you ought to know.",
                   greeting=[is_set("ws_reported"), is_set("ws_amended", False)]),
              line(17, "I'll take the next train. Just don't let them put you in the room over the pump.",
                   greeting=[is_set("ws_mira_held"), is_set("ws_reported", False), is_set("ws_amended", False)]),
              line(20, "I told him that was my good sock. [short pause] Have you found somewhere to stay?",
                   choice("No. The bed was yours.", 21, needs=[carrying(BUNK, False), is_set("sq_cot", False)]),
                   choice("[Show book] Do you know these people?", 22, needs=[carrying(BOOK)]),
                   choice("Any news from Canal Nine?", 23, needs=[is_set("sq_listed")]),
                   choice("How are you doing?", 24), choice("See you, Mira."),
                   greeting=[outside, is_set("sq_arrived")]),
              line(21, "We could put you up behind the kiosk. Ask Lev. He owes you as much as I do."),
              line(22, "Don't show that to anybody in uniform. I know three of those names.", apply=[flag("sq_warned")]),
              line(23, "They're putting a man on the landing at Canal Nine. Somebody gave them a list."),
              line(24, "I thought I'd be back on the train by now. [short pause] Thank you."),
          ], "Is the line moving yet?")


def porter(p):
    asking = [is_set("ws_settled", False), is_set("ws_sent", False), is_set("ws_working", False)]
    sheet = [carrying(COPY), is_set("ws_working", False), is_set("ws_settled", False)]
    def fetch():
        return choice("Let me get the sheet for you.", 11,
                      needs=[is_set("ws_sent", False), carrying(COPY, False), is_set("ws_settled", False)],
                      apply=[flag("ws_sent"), action("quest_start", quest=BLUE), fire("lg_wicket", "Open")])
    def sign():
        return choice("[Give carbon sheet] Put me on the evening mail.", 12, needs=sheet,
                      apply=[take(COPY), give(PASS), flag("ws_working"), fire("lg_wicket", "Open"),
                             reputation(PORTERS, 3), action("xp", value=15)])
    def promise():
        offer = choice("Give me a name to use. I'll sign when the cart comes in.", 22,
                       needs=[*asking, carrying(COPY, False)],
                       apply=[give(PASS), flag("ws_working"), flag("ws_credit"), fire("lg_wicket", "Open")])
        offer.check = dict(skill="speech", value=25)
        offer.fail_next = 23
        return offer

    actor(p, IVO, "Ivo Varga", PORTERS, "humans/group02/male_08",
          [(LUGGAGE, 11, (170, 125, 4), 0, [])],
          [duty("i_clerk", "Claims window", yaw=0)], [
              line(0, "Put the number under the grille. Fold it once, so they can't read it from the door.",
                   choice("Two of us got six one seven.", 10,
                          needs=[*asking, is_set("ws_compared")]),
                   choice("Have you got any work?", 20, needs=asking),
                   sign(),
                   choice("Where did you say the sheet was?", 11,
                          needs=[is_set("ws_sent"), carrying(COPY, False), is_set("ws_settled", False),
                                 is_set("ws_working", False)]),
                   choice("I owe you a signature.", 24,
                          needs=[is_set("ws_credit"), is_set("ws_signed", False)],
                          apply=[flag("ws_signed"), reputation(PORTERS, 2)]),
                   choice("Where do I take this chit?", 13, needs=[carrying(PASS), is_set("ws_through", False)]),
                   choice("Just looking for my things.")),
              line(10, "Six one seven? Give me a second. [short pause] Oh, you poor sods. He's run the same roll through twice.",
                   choice("Can you get us both out?", 20),
                   choice("I could tell the officer it was a mistake.", 21), sign(),
                   choice("I need a minute.")),
              line(11, "Through the little gate. Office on the right. Blue paper under the lamp. "
                       "Just the top sheet, if you please."),
              line(12, "There. That's your whole evening gone. That's my whole evening saved. "
                       "Take it back to control."),
              line(13, "Show the officer. He'll open the parcels gate. Ask for the foreman on the square."),
              line(20, "One of my lads didn't turn up. Bring me the carbon sheet from the mail office, "
                       "I'll put you on his cart.",
                   fetch(), sign(),
                   promise(),
                   choice("Where's the office?", 11, needs=[is_set("ws_sent")]),
                   choice("I should think about it.")),
              line(21, "And he'll want the sheet with my name on it. Last time that happened we lost a very good clerk.",
                   fetch(), sign(), choice("I'll keep that in mind.")),
              line(22, "You're good at this. All right. But I want that signature before the last bell."),
              line(23, "You think they count the carts? They count the hands. Paper first.",
                   fetch(), choice("I'll find another way.")),
              line(24, "Sign just there. Good. Now if anyone asks, I never let you through that gate."),
          ], "What is it now?")
    place(p, LUGGAGE, 20, "item", (-182, -320, 41), 78, name="lg_counterfoil", classname=COPY)


def officer(p):
    valid = [is_set("ws_settled", False), carrying(SLIP)]
    normal = [take(SLIP), flag("ws_claimed"), flag("ws_cleared"), flag("ws_settled"),
              fire("ws_control_gate", "Open")]
    actor(p, WARD, "Civil Protection", CONTROL, "police",
          [(STATION, 12, (121, -380, 3), 90, [])],
          [duty("g_booth", "Inspect transfer slips", yaw=90)], [
              line(0, "Citizen. Read the number on your transfer slip. Slowly.",
                   choice("Six one seven.", 10, needs=valid, apply=normal),
                   choice("Another passenger was issued the same number.", 11,
                          needs=[*valid, is_set("ws_compared")]),
                   choice("[Show mail chit] I'm on cart three.", 12,
                          needs=[carrying(PASS), is_set("ws_settled", False)],
                          apply=[flag("ws_cleared"), flag("ws_settled"), flag("ws_shift"),
                                 fire("ws_parcel_gate", "Open"), reputation(PORTERS, 1)]),
                   choice("I don't have a ticket.", 13,
                          needs=[carrying(SLIP, False), carrying(PASS, False), is_set("ws_settled", False)]),
                   choice("Which way is the street?", 14, needs=[is_set("ws_settled")]),
                   choice("One moment.")),
              line(10, "Six one seven. Confirmed. Take the centre gate. Keep moving."),
              line(11, "Identify the other passenger.",
                   choice("The woman by the train. She showed me the number.", 20,
                          needs=valid, apply=[*normal, flag("ws_reported"), reputation(CONTROL, 3),
                                             reputation(RESIDENTS, -6)]),
                   choice("My mistake. I read it upside down.", 21)),
              line(12, "Work detail. Use the side gate. Report at the loading steps."),
              line(13, "No paper, no allocation. Try the baggage desk."),
              line(14, "Through the hall. Keep to the marked exits.", greeting=[is_set("ws_cleared")]),
              line(20, "Copy. You can go. [short pause] Dispatch, we have a second six one seven.",
                   apply=[fire("ws_discrepancy", "PlaySound", delay=6.5)]),
              line(21, "Step away from the window."),
          ], "Papers.", police=True)


def allocation(p):
    q = model.Quest(HOUSING)
    q.title = en("The Other Half")
    q.desc = en("Control called my number. Window Two has the last word on who sleeps in that bed.")
    slot = model.Stage()
    slot.title = en("Window Two")
    slot.desc = en("The housing desk is opposite the waiting area. Once the book closes, the name stays.")
    slot.objectives = [
        task("decide", "Settle the claim on number 617.", "cond", ZORA, checks=[is_set("ws_allocated")]),
    ]
    slot.final = True
    q.stages = [slot]
    q.fail_on_kill = [ZORA]
    q.xp = 10
    p.quests.append(q)
    event(p, "ws_allocation", "when", action("quest_start", quest=HOUSING),
          where=STATION, needs=[is_set("ws_through"), is_set("ws_claimed"), action("alive", target=ZORA)])
    # The ledger amendment and the passenger making it back are different
    # facts. Keep the report and the original reputations on the record.
    event(p, "ws_recall", "when", flag("ws_mira_safe"), reputation(RESIDENTS, 3),
          where=STATION, needs=[is_set("ws_amended"), is_set("ws_mira_safe", False),
                                action("npc_zone", name="ws_hall", target=MIRA)])
    event(p, "ws_reopen", "map_enter", fire("ws_control_gate", "Open"), where=STATION,
          needs=[is_set("ws_amended")], once=False)

    pending = [is_set("ws_through"), is_set("ws_claimed"), is_set("ws_allocated", False)]
    other = [*pending, action("alive", target=MIRA)]
    def keep():
        return choice("Put my name down.", 10, needs=pending,
                      apply=[flag("ws_allocated"), flag("ws_bunk"), give(BUNK), give(STUB), flag("ws_meal")])

    def amend():
        return choice("[Give up the bed] Call the other passenger back. She can have it.", 13,
                      needs=other, apply=[flag("ws_allocated"), flag("ws_amended"), flag("ws_sock"),
                                         fire("ws_control_gate", "Open"), reputation(CONTROL, -2)])

    def kiosk():
        return choice("Which kiosk?", 24, apply=[flag("ws_kiosk")])

    actor(p, ZORA, "Zora Farkas", RESIDENTS, "humans/group01/female_06",
          [(STATION, 13, (599, -832, 3), 180, [])],
          [duty("z_window", "Housing register", yaw=180)], [
              line(0, "One at a time, please. Just you? Oh. I thought there were two of you.",
                   choice("Six one seven. Where am I staying?", 14, needs=other),
                   keep(),
                   choice("What happens to the other passenger?", 12, needs=other),
                   choice("[Show mail chit] Do I eat here?", 20, needs=[is_set("ws_shift"), carrying(PASS)]),
                   choice("Can I use the slip if I missed control?", 21,
                          needs=[is_set("ws_unlisted"), carrying(SLIP)]),
                   choice("I don't have a number anymore.", 23, needs=[is_set("ws_claimed", False)]),
                   choice("[Give health vial] That hand needs looking at.", 22,
                          needs=[carrying("item_healthvial"), is_set("ws_meal", False),
                                 is_set("ws_claimed", False)],
                          apply=[take("item_healthvial"), flag("ws_meal"), give(STUB), reputation(RESIDENTS, 1)]),
                   choice("Can I make a call from here?", 32, needs=[is_set("ws_phone", False)]),
                   choice("How do I get to Canal Nine?", 31, needs=[is_set("ws_bunk")]),
                   choice("I've changed the allocation. Where can I go?", 30, needs=[is_set("ws_amended")]),
                   choice("I'll come back.")),
              line(10, "Canal Nine. Stair C. You get the lower bunk. If somebody's in it, don't wake them. Fetch the porter.", choice("What about food?", 11), choice("Where's Canal Nine?", 31), choice("Thanks.")),
              line(11, "Take the blue stub to the canteen. They'll ask if you brought a spoon. Say yes, or they'll charge you for one."),
              line(12, "Then she's on the next train. [short pause] You can give up the bed. Up to you. I have to close the book.", amend(), keep(), choice("I need to think.")),
              line(13, "All right. I'll get her through. You didn't hear me say that, and you didn't see which key I pressed.", choice("Where am I going to sleep?", 30), choice("Thank you.")),
              line(14, "Six one seven? Control rang about that. Two people, one bed. I can put you down, but I can't put you both down.", choice("So what happens if I sign?", 15), keep(), amend(), choice("Hold the page.")),
              line(15, "If I put your name here, the one behind you is going back. Think a minute.", keep(), amend(), choice("Don't close the book yet.")),
              line(20, "That's a work chit. They'll feed you at the loading steps, under the bridge. Don't lose it."),
              line(21, "There's no punch mark. You came down the back stairs, didn't you? [short pause] Put that away.", choice("Then what do I do?", 23), choice("You never saw me.")),
              line(22, "Chemist's been shut all week. My hand's twice the size it ought to be. [short pause] Take this. It'll get you a hot meal."),
              line(23, "Nothing in the book for you. Ask at the kiosk. The man there sometimes needs a hand taking down the shutters.", kiosk(), choice("I'll manage.")),
              line(24, "Across the square. Green roof, next to the iron steps. He used to print the evening paper in there."),
              line(30, "You gave up your place. That's more than I'd have done. Try the kiosk across the square.", kiosk(), choice("I'll find it.")),
              line(31, "Canal Nine is on the far bank. You want the footbridge behind the pump house."),
              line(32, "The telephones? They cut the lines years ago. [short pause] There's one still rings sometimes. Don't ask me how.", apply=[flag("ws_phone")]),
          ], "Yes, dear?")


def evening_mail(p):
    for item, label, desc, body in (
        (PAY, "Mail crew meal ticket", "One portion at the Canal Nine canteen.",
         "EVENING MAIL   Cart 3\nRedeem once before the morning collection.\n\nB."),
        (BOOK, "Cart three delivery book", "Four bags received. The back page is folded in.",
         "WEST PARCELS    No. 3\nPump house. Four sacks in good order.\n"
         "Signed, duty mechanic.\n\n"
         "Under the fold, in pencil\n"
         "Malin, Canal Nine, landing C. Two knocks.\n"
         "G. Barta, rooms above the chemist.\n"
         "Rosa has moved. Keep hers at the stand.\n\n"
         "Please don't send this page back to the office. L."),
        (RECEIPT, "Pump house receipt", "The names are safe with Lev.",
         "WEST PARCELS    No. 3\nPump house. Four sacks in good order.\n"
         "Signed, duty mechanic.\n\n"
         "A line of little holes along the edge shows where another leaf used to be.")):
        p.items.append(rpgdata.ItemDef(id=item, base="note", category="note", name=en(label),
                       desc=en(desc), text=en(body), weight=0., value=0,
                       model="models/props_lab/clipboard.mdl" if item == BOOK else "models/props_c17/paper01.mdl", quest=True))

    q = model.Quest(RUN)
    q.title = en("Return to Sender")
    q.desc = en("A handcart is missing from the evening post. The crew won't get paid without a signature.")
    missing = model.Stage()
    missing.title = en("Handcart three")
    missing.desc = en("Follow the tram lines west, past the iron stairs. Look in the repair yard by the red shutter.")
    missing.objectives = [
        task("find", "Find the book on cart three.", "cond", "sq_mail_book", checks=[is_set("sq_found")]),
    ]
    stamp = model.Stage()
    stamp.title = en("The names on the back")
    stamp.desc = en("Bela needs the pump house stamp. Somebody has pencilled private addresses on the last page.")
    stamp.objectives = [
        task("check", "Ask Lev at the newsstand about the addresses.", "cond", LEV, optional=True,
             checks=[is_set("sq_checked")]),
        task("settle", "Settle the count with Bela at the loading steps.", "cond", BELA,
             checks=[is_set("sq_paid")]),
    ]
    stamp.final = True
    q.stages = [missing, stamp]
    q.xp = 50
    q.fail_on_kill = [BELA]
    p.quests.append(q)
    place(p, SQUARE, 31, "item", (-1494, -477, -2), 90, name="sq_mail_book", classname=BOOK,
          conditions=[is_set("sq_found", False)])
    # A book found before the foreman must also work. Keep the objective
    # true after separating the receipt and after surrendering the paper.
    event(p, "sq_pickup", "when", flag("sq_found"), where=SQUARE, needs=[carrying(BOOK)])
    event(p, "sq_request", "when", flag("sq_hired"), action("quest_start", quest=RUN),
          where=SQUARE, needs=[is_set("sq_found"), is_set("sq_hired", False),
                               is_set("sq_paid", False), action("alive", target=BELA)])
    event(p, "sq_attest", "when", take(PASS),
          needs=[is_set("sq_paid"), carrying(PASS)])
    event(p, "sq_stand_closed", "kill", flag("sq_no_vendor"), target=LEV)


def newsagent(p):
    # Only the holder of Lev's invitation has a reason to use his back
    # door. The cot marker and door are separate from the vendor's spot.
    place(p, SQUARE, 32, "marker", (-426, -327, -30), 0, name="sq_news_cot", kind="rest",
          conditions=[is_set("sq_cot")])
    event(p, "sq_night", "rest", flag("sq_slept"), where=SQUARE, target="sq_news_cot")
    event(p, "sq_latch", "when", fire("sq_news_door", "Unlock"),
          where=SQUARE, needs=[is_set("sq_cot")])
    event(p, "sq_return", "map_enter", fire("sq_news_door", "Unlock"),
          where=SQUARE, needs=[is_set("sq_cot")], once=False)
    fresh = [is_set("sq_told", False), is_set("sq_lost", False)]
    in_hand = [carrying(BOOK), is_set("sq_torn", False), is_set("sq_paid", False)]
    def show():
        return choice("[Open book] Who wrote these addresses?", 21, needs=in_hand)
    def room(*, invited=False):
        # The dialog server filters replies before running the line's entry
        # actions. These two invitations themselves grant permission.
        return choice("Where do I sleep?", 31, needs=[] if invited else [is_set("sq_cot")])
    def phone():
        return choice("The clerk mentioned a telephone.", 30,
                      needs=[is_set("ws_phone"), is_set("sq_ring", False)])
    actor(p, LEV, "Lev", RESIDENTS, "humans/group01/male_07",
          [(SQUARE, 11, (-363, -279, -37), 90, [])], [
              duty("l_paper", "Keep the messages dry", yaw=90),
          ], [
              line(0, "What, the paper? You're about six years late. [short pause] Just messages now.",
                   choice("Mira got off the train. She's right outside.", 10, needs=[*fresh, is_set("sq_arrived")]),
                   choice("Your sister didn't get through.", 11,
                          needs=[*fresh, is_set("ws_mira_held"), is_set("ws_amended", False)]),
                   choice("Who are you waiting for?", 13, needs=[*fresh, is_set("sq_arrived", False),
                                                                 is_set("ws_mira_held", False)]),
                   choice("I'm sorry. It's about Mira.", 15, needs=[is_set("sq_lost"), is_set("sq_grief", False)]),
                   show(),
                   choice("Bela took the receipt.", 26, needs=[is_set("sq_spared"), is_set("sq_thanked", False)]),
                   choice("I gave the whole book to Bela.", 25, needs=[is_set("sq_listed"), is_set("sq_alarm", False)]),
                   choice("Will this satisfy the foreman?", 28, needs=[carrying(RECEIPT)]),
                   choice("What kind of messages?", 20), room(), phone(), choice("Goodbye.")),
              line(10, "Mira? She made it? [short pause] Oh, thank God. I owe you. Come round the side later, there's room on the floor.",
                   choice("She told me about the sock.", 14), room(invited=True), choice("We had the same ticket."),
                   apply=[flag("sq_told"), flag("sq_cot"), reputation(RESIDENTS, 1)]),
              line(11, "They kept her? Did she have her slip? [short pause] Wait. Let me write down which train.", choice("The one that came in at seven sixteen.", 12),
                   choice("I didn't see the platform."), apply=[flag("sq_told")]),
              line(12, "See the sock? Last winter I had a proper flag. They made me take it down.", apply=[flag("ws_sock")]),
              line(13, "My sister was on the morning train. [short pause] Dark hair, one little suitcase. They won't let me in to meet her.", choice("How will she know you're here?", 12), choice("I hope she made it.")),
              line(14, "If she tells you she wasn't scared, ask her which foot's gone cold."),
              line(15, "Don't tell me how it happened. [short pause] Please. Just leave me alone.", apply=[flag("sq_grief"), flag("sq_told")]),
              line(20, "The postman brings me letters. People write here when they can't give an address. I keep them until somebody asks.", show(),
                   choice("Where does the postman leave his cart?", 27, needs=[is_set("sq_found", False)]),
                   phone(), choice("I see.")),
              line(21, "The list is for the mail office. See the pencil marks on the back? Those are mine. Which door to knock on. Which ones to leave alone.",
                   choice("How do I get the crew paid?", 22, needs=in_hand),
                   choice("He'll want the whole book.", 24), choice("Give me a minute."),
                   apply=[flag("sq_checked")]),
              line(22, "Let me have the back page. You still get your receipt, and the people on it get to sleep tonight.",
                   choice("[Leave the names] Just the receipt, then.", 23, needs=in_hand,
                          apply=[take(BOOK), give(RECEIPT), flag("sq_found"), flag("sq_torn"),
                                 reputation(RESIDENTS, 2)]),
                   choice("No. I'm keeping it.", 24)),
              line(23, "There. [short pause] He'll count the bags twice, but he never counts the pages.", choice("Who do I give this to?", 28), choice("Thank you.")),
              line(24, "Then take it back to the loading steps. I'd do it myself, but he knows my handwriting."),
              line(25, "You gave them the whole book? [short pause] I have to get word to those houses. Now.", apply=[flag("sq_alarm")]),
              line(26, "He took it? Good. I'll have a bed made up for you behind the counter.", room(invited=True), choice("I appreciate it."),
                   apply=[flag("sq_thanked"), flag("sq_cot")]),
              line(27, "The postman usually comes past here. Last I saw, his cart had lost a wheel. Try the repair yard, past the iron stairs."),
              line(28, "You kept the receipt? Give it to the foreman under the bridge. I can manage the rest."),
              line(30, "There's a phone on the wall by the mail office. Pick it up if it rings twice. Any more than that, let it ring.", apply=[flag("sq_ring")]),
              line(31, "You can sleep here. Take your boots off when you come in. I sleep under that shelf."),
          ], "Any word?")


def foreman(p):
    looking = [is_set("sq_found", False), is_set("sq_hired", False),
               carrying(BOOK, False), carrying(RECEIPT, False)]
    owed = [is_set("sq_paid", False)]
    whole = [*owed, carrying(BOOK), is_set("sq_torn", False)]
    cut = [*owed, carrying(RECEIPT), is_set("sq_torn")]
    def offer():
        return choice("I'll look for it.", 12, needs=looking,
                      apply=[flag("sq_hired"), action("quest_start", quest=RUN)])
    def hired():
        return choice("Where do I start looking?", 11, needs=[*owed, is_set("sq_found", False)])
    def close(item, outcome):
        return [take(item), flag("sq_found"), flag("sq_paid"), flag(outcome), give(PAY),
                reputation(PORTERS, 2)]
    actor(p, BELA, "Bela", PORTERS, "humans/group02/male_09",
          [(SQUARE, 12, (581, 422, -38), 148, [])],
          [duty("b_count", "Count the carts", yaw=148)], [
              line(0, "You with parcels? Good. Tell me what happened to number three.",
                   choice("What's number three?", 10, needs=looking),
                   choice("[Show chit] Ivo put me on the evening run.", 14, needs=[carrying(PASS), *looking]),
                   choice("[Show book] Is this your stamp?", 20, needs=whole),
                   choice("[Show receipt] Four bags at the pump house.", 22, needs=cut),
                   choice("Remind me where to look.", 11, needs=[is_set("sq_hired"), is_set("sq_found", False)]),
                   choice("What's so important about the count?", 15, needs=owed),
                   choice("Where can I use the ticket?", 24, needs=[is_set("sq_paid")]), choice("Good luck.")),
              line(10, "One, two. There should be three handcarts up here. The one from the pump house never came back.", hired(),
                   choice("What's it worth to you?", 13, needs=[carrying(PASS, False)]),
                   offer(), choice("I'm not with the post.")),
              line(11, "Walk past the newspaper stand. Keep the tracks on your left. You'll see a yard with a red shutter.", offer(), choice("All right.")),
              line(12, "If you find the cart, leave it. Bring me the delivery book. I need the stamp on the front.", hired(), choice("Leave it to me.")),
              line(13, "I can put you on the shift if you bring it in. That's a meal and a place in the van till morning.", offer(), choice("No deal.")),
              line(14, "A chit from the station, eh? You've got the job. Go and find that book.", hired(), offer(), choice("I'll be back.")),
              line(15, "If I don't close this run by the count, the whole crew goes short a day's rations. Including you.", offer(), choice("Understood.")),
              line(20, "Let me see. [short pause] Pump house, four bags, all signed for. What's this on the back?",
                   choice("See for yourself.", 21, needs=whole),
                   choice("Wait. I need that back.", 26)),
              line(21, "Names and house numbers. That's the kiosk man's writing. The boys at the post will want a look at this.",
                   choice("[Hand over book] Give them the names.", 25, needs=whole,
                          apply=[*close(BOOK, "sq_listed"), reputation(CONTROL, 2), reputation(RESIDENTS, -4)]),
                   choice("[Keep book] I haven't finished reading.", 26)),
              line(22, "All I need's the stamp. Now where's the rest of the book?",
                   choice("[Hand over receipt] Lev needed the addresses.", 23, needs=cut,
                          apply=[*close(RECEIPT, "sq_spared"), reputation(RESIDENTS, 1)]),
                   choice("[Keep receipt] Give me a minute.", 26)),
              line(23, "Well, you can tell him he owes me one. Here's your share. There's room in the van if you need it.", choice("Where do we eat?", 24), choice("Thanks, Bela.")),
              line(24, "Take your ticket to the canteen across the canal. Tell them you're with me. Don't go back for seconds."),
              line(25, "Fair enough. Here, these are yours. I'll take the book up to the post.", choice("Where can I eat?", 24), choice("Good.")),
              line(26, "Bring me the paper when you've made up your mind. I'll be here."),
              line(27, "That's you paid up. If you want a lift in the morning, get in the van before six.", choice("What about food?", 24), choice("All right."),
                   greeting=[is_set("sq_paid")]),
          ], "What is it?")


def districts(p):
    # First matching display name wins in the save browser. Keep local
    # rooms ahead of the larger ground-level and district footprints.
    for cell, rid, tag, title, foot, span in (
        (SQUARE, 41, "sq_kiosk", "Evening Post", (-363, -305, -43), [210, 174, 135]),
        (SQUARE, 42, "sq_yard", "Tram repair yard", (-1464, -488, -54), [740, 574, 202]),
        (SQUARE, 43, "sq_over", "Terez Overpass", (0, 268, 226), [4776, 580, 330]),
        (SQUARE, 49, "sq_square", "West Station Square", (0, -480, -64), [4800, 3584, 1370]),
        (STATION, 49, "ws_station", "West Station", (0, 0, -192), [8600, 8600, 1600]),
        (LUGGAGE, 49, "lg_parcels", "Left Luggage", (0, 0, -192), [2500, 2500, 640]),
    ):
        place(p, cell, rid, "zone", foot, name=tag, size=span, display_name=en(title))


def make_project(game, *, create=True):
    p = model.Project()
    p.settings.game_dir = p.settings.mod_dir = str(game)
    p.settings.languages = ["english"]
    p.settings.base_language = "english"
    p.settings.test_map = STATION
    p.newgame = dict(map=STATION, name="Citizen", time=7.28, weather="partlycloudy", create=create)
    # The editor exports scripts/rpg/rpg.txt only for a campaign with
    # character definitions. Keep fresh instances for independent builds.
    p.traits = rpgchar.stock_traits()
    p.perks = rpgchar.stock_perks()
    ledger(p)
    arrival(p)
    carbon(p)
    passenger(p)
    porter(p)
    officer(p)
    allocation(p)
    evening_mail(p)
    newsagent(p)
    foreman(p)
    districts(p)
    return p
