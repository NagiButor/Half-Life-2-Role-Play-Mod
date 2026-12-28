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
from dlgedit import model, rpgdata
from dlgedit.worlddata import Faction, MapLayer, Package, Ref

STATION = "c27_station"
LUGGAGE = "c27_luggage"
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


def place(p, cell, rid, kind, xyz, yaw=0, **values):
    layer = p.maps.setdefault(cell, MapLayer(cell))
    ref = Ref(rid, kind, xyz)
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
    # Her brother's improvised signal is visible on the square later.
    def handover():
        return choice("Here. Give them my half as well. I'll find my own way out.", 12,
                      needs=[carrying(SLIP), is_set("ws_settled", False)],
                      apply=[take(SLIP), flag("ws_given"), reputation(RESIDENTS, 2)])
    actor(p, MIRA, "Mira", RESIDENTS, "humans/group01/female_04",
          [(STATION, 10, (-218, -68, 4), 143, [])], [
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
                   greeting=[is_set("ws_mira_safe"), action("map", value=STATION)]),
              line(16, "You told him? I showed you because I thought you ought to know.",
                   greeting=[is_set("ws_reported"), is_set("ws_amended", False)]),
              line(17, "I'll take the next train. Just don't let them put you in the room over the pump.",
                   greeting=[is_set("ws_mira_held"), is_set("ws_reported", False), is_set("ws_amended", False)]),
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


def make_project(game, *, create=True):
    p = model.Project()
    p.settings.game_dir = p.settings.mod_dir = str(game)
    p.settings.languages = ["english"]
    p.settings.base_language = "english"
    p.settings.test_map = STATION
    p.newgame = dict(map=STATION, name="Citizen", time=7.28, weather="partlycloudy", create=create)
    ledger(p)
    arrival(p)
    carbon(p)
    passenger(p)
    porter(p)
    officer(p)
    allocation(p)
    return p
