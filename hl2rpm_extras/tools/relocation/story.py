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
import tailor_case
import file_press

STATION = "c27_station"
LUGGAGE = "c27_luggage"
SQUARE = "c27_square"
NINE = "c27_nine"
LANDING = "c27_landing"
PUMP = "c27_pump"
DISPATCH = "c27_dispatch"
CHEMIST = "c27_chemist"
INDUSTRIAL = "c27_industrial"
ROAD = "c27_road"
WASH = "c27_wash"
LIDA = "c27_lida"
BARTA = "c27_barta"
CASE = "c27_case"
GLASS = "c27_vial_empty"
KAREL = "c27_karel"
TIBOR = "c27_tibor"
ROSA = "c27_rosa"
LETTER = "c27_rosa_letter"
LOST_POST = "c27_number"
OSKAR = "c27_oskar"
HANA = "c27_hana"
MALIN = "c27_malin"
EMIL = "c27_emil"
CONSTABLE = "c27_detail"
SOUP = "c27_soup"
PATCH = "c27_lug"
COLD = "c27_cold"
LOOP = "c27_two_knocks"
WIRE = "c27_relay"
LEV = "c27_lev"
BELA = "c27_bela"
RUN = "c27_cart"
BOOK = "c27_book"
RECEIPT = "c27_receipt"
PIN = "bobby_pin"
COUNTERFOIL = "c27_alterations"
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
JUDIT = "c27_judit"
VIKTOR = "c27_viktor"
SHIFT_CARD = "c27_timecard"
CALL_SLIP = "c27_call"
QUEUE = "c27_queue"
ANDOR = "c27_andor"
NELLI = "c27_nelli"
BOOTS = "c27_lefts"
PAIR = "c27_boots"
BOOT_JOB = "c27_feet"
SAVA = "c27_sava"
DENI = "c27_deni"
TICKET = "c27_weight_ticket"
WEIGHT = "c27_weight"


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


def give(item, count=1):
    return action("give", item=item, count=count)


def take(item):
    return action("take", item=item, count=1)


def reputation(faction, n):
    return action("rep", faction=faction, value=n)


def trust(who, delta):
    """Personal standing, shared with the witness and pricing rules on the server."""
    return action("var", name="trust."+who, op="add", value=delta)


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


def event(p, key, on, *actions, where="", target="", needs=(), once=True, prompt="", npc_action=""):
    e = model.Event(key)
    e.on = on
    e.map = where
    e.target = target
    e.once = once
    if prompt:
        e.prompt = en(prompt)
    if npc_action:
        e.npc_action = en(npc_action)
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
    n.actor.crime_role = "guard" if police else "civilian"
    n.actor.hate_on_dmg = False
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


def desk_evidence(p):
    """The carbon bears two ranges, not the identity of the second passenger."""
    press, blank = "ws_blotter", "ws_routing"
    event(p, "ws_layout", "use", flag("ws_form_read"),
          journal("Window Two. One bed per number. The last two boxes are car and transfer number."),
          where=STATION, target=blank, once=False)
    event(p, "ws_faint", "use",
          journal("Two rows on the carbon. The headings have rubbed off. There are blanks at the other end."),
          where=STATION, target=press, once=False,
          needs=[is_set("ws_form_read", False), action("stat", name="int", op="<", value=6),
                 is_set("ws_imprint", False), is_set("ws_seen_tally", False)])
    # Reading again, or returning with a clean form, must leave only a
    # single evidence flag. The mail job still requires the office original.
    event(p, "ws_compare_forms", "use", flag("ws_imprint"),
          journal("07.16    Car one ends at 617. Car two starts at 617. They issued it twice."),
          where=STATION, target=press, once=False,
          needs=[{**is_set("ws_form_read"), "or": True}, {**is_set("ws_imprint"), "or": True},
                 {**is_set("ws_seen_tally"), "or": True}, action("stat", name="int", op=">=", value=6)])


def arrival(p):
    desk_evidence(p)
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
    q.outcomes = [
        ("ws_crossed", en("I reached the ticket hall.")),
        ("ws_unlisted", en("I got past Control without registering my slip.")),
        ("ws_left_behind", en("I went through without giving Mira my half of the slip.")),
        ("ws_honour", en("Mira made it through the gate with both slips.")),
        ("ws_read_tally", en("Cars one and two both carried number 617. The list is above the checkpoint.")),
        ("ws_recall", en("The allocation was corrected. Mira made it through.")),
    ]
    q.xp = 35
    p.quests.append(q)
    event(p, "ws_arrival", "map_enter", give(SLIP), action("quest_start", quest=QUEST),
          where=STATION)
    place(p, STATION, 30, "zone", (0, -916, 0), name="ws_hall", size=[1116, 445, 156],
          display_name=en("Ticket hall"))
    event(p, "ws_read_tally", "use", flag("ws_seen_tally"),
          journal("07.16   Car one ends at 617. Car two starts at 617. Both slips are genuine."),
          where=STATION, target="ws_tally", once=False)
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
    # A transfer, a denunciation and a correction are three separate deeds.
    # Observe their durable flags once, including on an older city save. Never
    # overwrite a witness penalty or grant trust on each return to the station.
    for deed, delta in (("ws_given", 18), ("ws_reported", -20), ("ws_amended", 12)):
        event(p, deed+"_standing", "when", trust(MIRA, delta),
              needs=[is_set(deed), action("alive", target=MIRA)])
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
    fetch.desc = en("Through the staff gate, follow the OFFICE sign. "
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
                      needs=[carrying(SLIP), is_set("ws_settled", False), is_set("ws_given", False)],
                      apply=[take(SLIP), flag("ws_given"), reputation(RESIDENTS, 2)])
    # Face disembarking passengers from the hall side of the aisle. The
    # east railing ends at y=2. Leave enough room to turn for the benches,
    # even while the woman from the other platform crosses to baggage.
    waiting = (-225, -121, 4)
    actor(p, MIRA, "Mira", RESIDENTS, "humans/group01/female_04",
          [(STATION, 10, waiting, 129, [is_set("sq_passed", False), is_set("sq_arrived", False)]),
           (SQUARE, 10, (35, 1004, 4), -90, [{**reached, "or": True}, is_set("sq_arrived"),
                                            is_set("sq_lost", False)])], [
              duty("m_paper", "Look for Lev by the customer rail", at=(-505, -193, -38), yaw=46, needs=[outside]),
              duty("m_amend", "Answer the corrected allocation", at=(-345, -860, 4), yaw=20,
                   needs=[is_set("ws_amended")]),
              duty("m_cross", "Wait in the ticket hall", at=(-345, -860, 4), yaw=20,
                   needs=[is_set("ws_given"), is_set("ws_through")]),
              # Keep the cross-aisle from the baggage doors to the guard clear.
              duty("m_line", "Wait beside control", at=(-203, -376, 5), yaw=18,
                   needs=[is_set("ws_given")]),
              duty("m_hold", "Wait at the shutter", at=(-475, -306, 5), yaw=-110,
                   needs=[is_set("ws_reported")]),
              duty("m_return", "Wait for the return train", at=(-461, 319, 4), yaw=-14,
                   needs=[is_set("ws_mira_held")]),
              duty("m_train", "Check the next passenger", at=waiting, yaw=129),
          ], [
              line(0, "Hey, can I see the number on your slip? Six one seven? I thought so. Look at mine.",
                   choice("Suppose I go first?", 10, needs=[carrying(SLIP), is_set("ws_settled", False)]),
                   choice("Who's waiting for you?", 11,
                          needs=[is_set("ws_reported", False), is_set("ws_mira_sock", False)]),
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
                   handover(), choice("I'll look for it."), apply=[flag("ws_sock"), flag("ws_mira_sock")]),
              line(12, "Are you sure? [short pause] Here, write this down. The old newspaper kiosk. "
                       "If my brother's there, tell him Mira got off the train."),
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
                   choice("[Show book] Do you know these people?", 22,
                          needs=[carrying(BOOK), is_set("sq_paid", False), is_set("sq_torn", False)]),
                   choice("Any news from Canal Nine?", 23, needs=[is_set("sq_listed")]),
                   choice("How are you doing?", 24), choice("See you, Mira."),
                   greeting=[outside, is_set("sq_arrived")], apply=[flag("ws_sock"), flag("ws_mira_sock")]),
              line(21, "We could put you up behind the kiosk. Ask Lev. He owes you as much as I do."),
              line(22, "Don't show that to anybody in uniform. I know three of those names.",
                   choice("I need the stamp. Show me where I can fold the page.",
                          needs=[carrying(BOOK), is_set("sq_paid", False), is_set("sq_torn", False),
                                 is_set("sq_crease", False), action("alive", target=MIRA),
                                 action("var", name="trust."+MIRA, op=">=", value=12)],
                          apply=[flag("sq_crease"), journal("Mira folds a corner under the stamp. "
                                 "The crease fits the brass lip on the letter boxes inside the kiosk.")]),
                   choice("I'll keep it out of sight."), apply=[flag("sq_warned")]),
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
                          needs=[*asking, {**is_set("ws_compared"), "or": True},
                                 {**is_set("ws_seen_tally"), "or": True}, is_set("ws_imprint")]),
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


def housing_copy(state):
    """Refresh the visible carbon at Window Two without replaying the transaction."""
    group = file_press.FORMS.index(state) + 1
    return [flag("ws_press_live"), fire("ws_press", "SetBodyGroup", str(group))]


def officer(p):
    from seed_plot import control, inform
    from kin_scene import challenge, challenge_lines
    valid = [is_set("ws_settled", False), carrying(SLIP)]
    normal = [take(SLIP), flag("ws_claimed"), flag("ws_cleared"), flag("ws_settled"),
              fire("ws_control_gate", "Open"), *housing_copy("open")]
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
                   inform(), choice("Which way is the street?", 14, needs=[is_set("ws_settled")]),
                   *challenge(),
                   choice("One moment.")),
              line(10, "Six one seven. Confirmed. Take the centre gate. Keep moving."),
              line(11, "Identify the other passenger.",
                   choice("The woman by the train. She showed me the number.", 20,
                          needs=valid, apply=[*normal, flag("ws_reported"), reputation(CONTROL, 3),
                                             reputation(RESIDENTS, -6)]),
                   choice("My mistake. I read it upside down.", 21)),
              line(12, "Work detail. Use the side gate. Report at the loading steps."),
              line(13, "No paper, no allocation. Try the baggage desk."),
              line(14, "Through the hall. Keep to the marked exits.", inform(), *challenge(), choice("Understood."),
                   greeting=[is_set("ws_cleared")]),
              line(20, "Copy. You can go. [short pause] Dispatch, we have a second six one seven.",
                   apply=[fire("ws_discrepancy", "PlaySound", delay=6.5)]),
              line(21, "Step away from the window."),
              *control(), *challenge_lines(),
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

    # The desk can file a correction for the other passenger even if
    # Control never registered the player. Re-entry restores only the paper.
    for state, conditions in (("open", [is_set("ws_claimed"), is_set("ws_allocated", False)]),
                              ("issued", [is_set("ws_claimed"), is_set("ws_bunk")]),
                              ("amended", [is_set("ws_amended")])):
        event(p, "ws_file_"+state, "map_enter", *housing_copy(state), where=STATION,
              needs=conditions, once=False)
        # Loading a full .rpmsav does not fire map_enter. Old saves have
        # the booking flags but no saved press. Rebind the new prop once.
        # A current save, even mid-stroke, keeps its own animation and card.
        event(p, "ws_bind_"+state, "when", *housing_copy(state), where=STATION,
              needs=[is_set("ws_press_live", False), *conditions])

    pending = [is_set("ws_through"), is_set("ws_claimed"), is_set("ws_allocated", False)]
    other = [*pending, action("alive", target=MIRA)]

    def stamp(state):
        return [flag("ws_press_live"), fire("ws_press", "SetAnimation", state)]

    def keep():
        return choice("Put my name down.", 10, needs=pending,
                      apply=[flag("ws_allocated"), flag("ws_bunk"), give(BUNK), give(STUB),
                             flag("ws_meal"), *stamp("issued")])

    def correct():
        return [flag("ws_allocated"), flag("ws_amended"), fire("ws_control_gate", "Open"),
                reputation(CONTROL, -2), *stamp("amended")]

    def amend():
        return choice("[Give up the bed] Call the other passenger back. She can have it.", 13,
                      needs=other, apply=correct())

    def tally():
        # A car number proves duplication. It doesn't identify the woman to
        # Control, issue a second bunk or put an unregistered passenger on file.
        return choice("[Surrender slip] Car one ends at 617. Give the bed to whoever has the other slip.", 13,
                      needs=[{**is_set("ws_seen_tally"), "or": True}, is_set("ws_imprint"),
                             is_set("ws_through"), is_set("ws_unlisted"),
                             is_set("ws_claimed", False), is_set("ws_allocated", False),
                             is_set("ws_given", False), is_set("ws_amended", False), carrying(SLIP), action("alive", target=MIRA)],
                      apply=[take(SLIP), flag("ws_tally_filed"), *correct()])

    def kiosk():
        return choice("Which kiosk?", 24, apply=[flag("ws_kiosk")])

    actor(p, ZORA, "Zora Farkas", RESIDENTS, "humans/group01/female_06",
          [(STATION, 13, (599, -832, 3), 180, [])],
          [duty("z_window", "Housing register", yaw=180)], [
              line(0, "One at a time, please. Just you? Oh. I thought there were two of you.",
                   choice("Did Barta get here?", 33,
                          needs=[is_set("rx_zora"), is_set("rx_reported", False)],
                          apply=[flag("rx_reported"), reputation(RESIDENTS, 1)]),
                   choice("Barta says you ought to rest that hand.", 34,
                          needs=[action("talked", target=BARTA), is_set("rx_zora", False),
                                 is_set("rx_hand", False), is_set("rx_dead", False)]),
                   choice("Six one seven. Where am I staying?", 14, needs=other),
                   keep(),
                   choice("What happens to the other passenger?", 12, needs=other),
                   choice("[Show mail chit] Do I eat here?", 20, needs=[is_set("ws_shift"), carrying(PASS)]),
                   choice("Can I use the slip if I missed control?", 21,
                          needs=[is_set("ws_unlisted"), carrying(SLIP)]),
                   choice("I don't have a number anymore.", 23, needs=[is_set("ws_claimed", False)]),
                   choice("[Give health vial] That hand needs looking at.", 22,
                          needs=[carrying("item_healthvial"), is_set("ws_meal", False), is_set("rx_zora", False),
                                 is_set("ws_claimed", False)],
                          apply=[take("item_healthvial"), flag("ws_meal"), flag("rx_hand"), give(STUB), reputation(RESIDENTS, 1)]),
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
              line(21, "There's no punch mark. You came down the back stairs, didn't you? [short pause] Put that away.",
                   tally(), choice("Then what do I do?", 23), choice("You never saw me.")),
              line(22, "Chemist's been shut all week. My hand's twice the size it ought to be. [short pause] Take this. It'll get you a hot meal."),
              line(23, "Nothing in the book for you. Ask at the kiosk. The man there sometimes needs a hand taking down the shutters.", kiosk(), choice("I'll manage.")),
              line(24, "Across the square. Green roof, next to the iron steps. He used to print the evening paper in there."),
              line(30, "You gave up your place. That's more than I'd have done. Try the kiosk across the square.", kiosk(), choice("I'll find it.")),
              line(31, "Canal Nine is on the far bank. You want the footbridge behind the pump house."),
              line(32, "The telephones? They cut the lines years ago. [short pause] There's one still rings sometimes. Don't ask me how.", apply=[flag("ws_phone")]),
              line(33, "He did. Had the box wrapped in newspaper. [short pause] Look. I can hold the stamp again."),
              line(34, "He sent you, did he? [short pause] I told him I'd stop if it hurt. You can't stop. The queue goes round the corner."),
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
        (RECEIPT, "Pump house receipt", "The stamp is still legible. The last page is gone.",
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
        task("check", "Check the addresses with Lev or examine the sorting boxes inside his kiosk.",
             "cond", "sq_letter_boxes", optional=True,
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
                               is_set("sq_paid", False), is_set("sq_filed", False), action("alive", target=BELA)])
    event(p, "sq_attest", "when", take(PASS),
          needs=[carrying(PASS), {**is_set("sq_paid"), "or": True}, is_set("sq_filed")])
    event(p, "sq_stand_closed", "kill", flag("sq_no_vendor"), target=LEV)


def escape_conditions():
    # Old saves may have both sq_alarm and ls_confirm. The patrol has
    # already taken the name in that case. Nobody can undo that visit.
    return [is_set("sq_listed"), {**is_set("sq_alarm"), "or": True}, is_set("sq_wire_alarm"),
            is_set("ls_confirm", False), is_set("ls_lost", False)]


def inspection_conditions():
    return [is_set("sq_listed"), is_set("sq_alarm", False), is_set("sq_wire_alarm", False),
            is_set("ls_clear", False)]


def loose_page(p, in_hand):
    """The address sheet fits a slot in the back of the kiosk.

    The empty perforations in a discarded receipt explain the sorting
    system. A careful reader can work it out without finding that copy.
    """
    p.items.append(rpgdata.ItemDef(id=PIN, base="generic", category="misc",
                   name=en("Hairpin"), desc=en("Black spring steel. Fits the small locks on street stalls."),
                   weight=.01, value=1, model="models/props_lab/box01a.mdl", stackable=True))
    p.items.append(rpgdata.ItemDef(id=COUNTERFOIL, base="note", category="note",
                   name=en("Alterations receipt"), desc=en("A row of holes runs along the right edge."),
                   text=en("WEST PARCELS     114\nTwo coats taken in. Pockets sewn shut as ordered.\n"
                           "Issued to Civil Protection, Market post.\n\n"
                           "On the reverse, in dressmaker's chalk\n"
                           "Marta, you sent both halves back again. That's how they found the woman upstairs. "
                           "Fold it over the edge of the brass boxes in the kiosk. Send in the stamp. "
                           "Leave the names with the old letters."),
                   weight=0., value=0, model="models/props_c17/paper01.mdl"))
    # At the western end of the bench beside the tree guard, outside
    # the footpath. Keep the same reference and the original shell name
    # for saves that already hold a partly emptied, unowned case.
    place(p, SQUARE, 61, "container", (-477, -772, -33.4), -7, name="sq_alterations", add_to_saves=True,
          model=tailor_case.ROOT+".mdl", display_name=en("Dressmaker's case"),
          keyvalues={"loot_previous_model": tailor_case.PREVIOUS},
          loot_items=[[PIN, 2], [COUNTERFOIL, 1]])
    at = dict(where=SQUARE, target="sq_letter_boxes")
    event(p, "sq_lip", "use", journal("Old brass boxes. The lip is worn sharp along one edge."),
          needs=[carrying(BOOK, False), is_set("sq_torn", False), is_set("sq_paid", False)], **at)
    event(p, "sq_match", "use", journal("[Intelligence 6] A scrap of chalk on the edge. You need a matching receipt."),
          needs=[*in_hand, carrying(COUNTERFOIL, False), is_set("hm_edge", False), is_set("sq_crease", False),
                 is_set("ir_edge", False),
                 action("stat", name="int", op="<", value=6)],
          once=False, **at)
    event(p, "sq_split", "confirm_use", take(BOOK), give(RECEIPT), flag("sq_found"),
          flag("sq_checked"), flag("sq_torn"), flag("sq_self_cut"),
          journal("Only the stamped receipt goes back. The addresses are in the unclaimed mail."),
          needs=[*in_hand, {**carrying(COUNTERFOIL), "or": True}, {**is_set("hm_edge"), "or": True},
                 {**is_set("sq_crease"), "or": True},
                 {**is_set("ir_edge"), "or": True},
                 action("stat", name="int", op=">=", value=6)],
          prompt="Tear off the names and slip them into the unclaimed mail?", **at)


def newsagent(p):
    from seam_allowance import kiosk_option, kiosk_warning
    from kin_scene import kiosk_choices, kiosk_lines
    # Lockpicking gives physical access only. Losing permission to stay
    # must not slam the door on a player already inside.
    guest = [is_set("sq_cot"), is_set("attacked."+LEV, False),
             is_set("theft."+LEV, False), is_set("sq_no_vendor", False)]
    place(p, SQUARE, 32, "marker", (-426, -327, -30), 0, name="sq_news_cot", kind="rest",
          conditions=guest)
    event(p, "sq_night", "rest", flag("sq_slept"), where=SQUARE, target="sq_news_cot", needs=guest)
    event(p, "sq_latch", "when", fire("sq_news_door", "Unlock"), where=SQUARE, needs=guest)
    event(p, "sq_return", "map_enter", fire("sq_news_door", "Unlock"),
          where=SQUARE, needs=guest, once=False)
    fresh = [is_set("sq_told", False), is_set("sq_lost", False)]
    # Old saves set sq_told on bad news too. Only good news also granted
    # shelter. An amended record must allow one correction, never two rewards.
    arrived = [is_set("sq_arrived"), is_set("sq_lost", False),
               {**is_set("sq_told", False), "or": True}, is_set("sq_cot", False)]
    # A first meeting can happen in the hall or at the rail. Keep direct
    # evidence from old saves, but the sock on its own is also Lev's rumour.
    knows_mira = [{**is_set("ws_compared"), "or": True},
                  {**is_set("ws_mira_sock"), "or": True}, action("talked", target=MIRA)]
    stranger = [is_set("ws_compared", False), is_set("ws_mira_sock", False),
                action("talked", target=MIRA, **{"not": True})]
    in_hand = [carrying(BOOK), is_set("sq_torn", False), is_set("sq_paid", False)]
    loose_page(p, in_hand)
    warn = [is_set("sq_listed"), is_set("sq_alarm", False), is_set("ls_confirm", False),
            is_set("ls_lost", False)]
    def show():
        return choice("[Open book] Who wrote these addresses?", 21, needs=in_hand)
    def room(*, invited=False):
        # The dialog server filters replies before running the line's entry
        # actions. These two invitations themselves grant permission.
        return choice("Where do I sleep?", 31, needs=[] if invited else [is_set("sq_cot")])
    def phone():
        return choice("The clerk mentioned a telephone.", 30,
                      needs=[is_set("ws_phone"), is_set("sq_ring", False),
                             is_set("ls_signal", False), is_set("ls_resolved", False)])
    # No regular retail supply. A pair of ration parcels and two refills
    # from the yard tap can change hands between deliveries. Do not shut
    # down the rest of the correspondence when the counter is closed.
    barter = choice("[Trade] Do you have anything put aside?",
                    needs=[is_set("sq_grief", False), is_set("ls_admitted", False),
                           is_set("sq_no_vendor", False), is_set("kin_confessed", False),
                           {**is_set("sq_listed", False), "or": True}, is_set("sq_alarm")])
    barter.trade = True
    seller = actor(p, LEV, "Lev", RESIDENTS, "humans/group01/male_07",
          [(SQUARE, 11, (-363, -279, -37), 90, [])], [
              duty("l_paper", "Keep the messages dry", yaw=90),
          ], [
              line(0, "What, the paper? You're about six years late. [short pause] Just messages now.",
                   choice("[Show letter] It's addressed to Rosa Kadar.", 36,
                          needs=[*letter_in_hand(), is_set("sq_listed", False)]),
                   choice("[Show letter] Can you still get this to Rosa?", 38,
                          needs=[*letter_in_hand(), is_set("sq_listed")]),
                   choice("Mira got off the train. She's right outside.", 10,
                          needs=[*arrived, *knows_mira]),
                   choice("There's a woman from the morning train by your rail.", 10,
                          needs=[*arrived, *stranger]),
                   choice("They stopped the woman with the other transfer slip.", 11,
                          needs=[*fresh, is_set("sq_held_told", False), is_set("ws_mira_held"),
                                 is_set("ws_amended", False)]),
                   choice("Who are you waiting for?", 13, needs=[*fresh, is_set("sq_arrived", False),
                                                                 is_set("ws_mira_held", False)]),
                   choice("I'm sorry. It's about Mira.", 15, needs=[is_set("sq_lost"), is_set("sq_grief", False)]),
                   show(), kiosk_option(), *kiosk_choices(),
                   choice("Bela took the receipt.", 26, needs=[is_set("sq_spared"), is_set("sq_thanked", False)]),
                   choice("I gave the whole book to Bela.", 25, needs=[*warn, is_set("ls_bluff", False)]),
                   choice("I gave them Malin's name.", 32, needs=[is_set("ls_confirm"), is_set("ls_admitted", False)]),
                   choice("I sent the patrol away from Malin.", 34, needs=[*warn, is_set("ls_bluff")]),
                   choice("Did Malin get there?", 35,
                          needs=[*escape_conditions(), is_set("ls_gone"), is_set("ls_safe", False)]),
                   choice("Will this satisfy the foreman?", 28, needs=[carrying(RECEIPT)]),
                   choice("Both phones under the bell are dead. How do parcels get through?", 30,
                          needs=[is_set("sq_wires_seen"), is_set("sq_ring", False), is_set("sq_patched", False),
                                 {**is_set("ws_phone", False), "or": True}, is_set("ls_signal")]),
                   choice("What kind of messages?", 20), room(), phone(), barter, choice("Goodbye.")),
              line(10, "Mira? She made it? [short pause] Oh, thank God. I owe you. Come round the side later, there's room on the floor.",
                   choice("She told me about the sock.", 14, needs=[is_set("ws_mira_sock")]),
                   room(invited=True),
                   choice("We had the same ticket.", needs=[is_set("ws_compared")]),
                   choice("Thank you, Lev.", needs=[is_set("ws_compared", False)]),
                   apply=[flag("sq_told"), flag("sq_cot"), trust(LEV, 20), reputation(RESIDENTS, 1)]),
              line(11, "They kept her? Did she have her slip? [short pause] Wait. Let me write down which train.", choice("The one that came in at seven sixteen.", 12),
                   choice("I didn't see the platform."), apply=[flag("sq_held_told")]),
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
                          apply=[take(BOOK), give(RECEIPT), flag("sq_found"), flag("sq_torn"), trust(LEV, 15),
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
              line(32, "At her door? [short pause] You stood at her door and gave them her name?",
                   choice("Can you warn the others?", 33), choice("Forget I came."), apply=[flag("ls_admitted"), trust(LEV, -20)]),
              line(33, "I'll get word to the others. [short pause] From now on, you leave the letters to me.",
                   apply=[flag("ls_others")]),
              line(34, "Good. I'll get her out through the laundry. There's a gate behind the boilers.",
                   apply=[flag("sq_alarm")]),
              line(35, "Her brother sent a boy round. She's with him now. [short pause] He wants his radio back.",
                   apply=[flag("ls_safe")]),
              line(36, "She comes by on Thursdays. The one day I keep a paper under the counter.",
                   choice("[Leave with Lev] Slip it inside.", 37,
                          needs=[*letter_in_hand(), is_set("sq_listed", False)],
                          apply=settle_letter("ds_kiosk")),
                   choice("I'll give it to her myself.")),
              line(37, "I'll see she gets it. If you're staying overnight, the door round the side is open."),
              line(38, "They've got the page with my handwriting. Who do you suppose picks up the mail here now?",
                   choice("Where can I find her?", 39), choice("I'll keep it.")),
              line(39, "Across the canal. Stair C. Follow the noise of the dryers."),
              kiosk_warning(), *kiosk_lines(),
              line(41, "If you need somewhere else to sleep tonight, try the side door."),
          ], "Any word?")
    seller.actor.vendor = dict(list="rpm_ration:2;rpm_water:2", money=8, markup=1.5, pays=.5,
                               restock_hours=48, currency="rpm_credits")


def foreman(p):
    looking = [is_set("sq_found", False), is_set("sq_hired", False),
               carrying(BOOK, False), carrying(RECEIPT, False)]
    owed = [is_set("sq_paid", False)]
    whole = [*owed, carrying(BOOK), is_set("sq_torn", False)]
    cut = [*owed, carrying(RECEIPT), is_set("sq_torn")]
    credit = [is_set("sq_self_cut", False), is_set("sq_no_vendor", False)]
    detached = [{**is_set("sq_self_cut"), "or": True}, is_set("sq_no_vendor")]
    def offer():
        return choice("I'll look for it.", 12, needs=looking,
                      apply=[flag("sq_hired"), action("quest_start", quest=RUN)])
    def hired():
        return choice("Where do I start looking?", 11, needs=[*owed, is_set("sq_found", False)])
    def close(item, outcome):
        return [take(item), flag("sq_found"), flag("sq_paid"), flag(outcome), give(PAY),
                action("deadline", name="sq_collection", value=6),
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
                   choice("What's it worth to you?", 13, needs=[carrying(PASS, False), is_set("sq_cancelled", False)]),
                   choice("What's it worth to you?", 32, needs=[carrying(PASS, False), is_set("sq_cancelled")]),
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
                   choice("[Hand over receipt] Lev needed the addresses.", 23,
                          needs=[*cut, *credit, is_set("sq_cancelled", False)],
                          apply=[*close(RECEIPT, "sq_spared"), reputation(RESIDENTS, 1)]),
                   choice("[Hand over receipt] Lev needed the addresses.", 31,
                          needs=[*cut, *credit, is_set("sq_cancelled")],
                          apply=[*close(RECEIPT, "sq_spared"), reputation(RESIDENTS, 1)]),
                   choice("[Hand over receipt] You asked for the stamp. There it is.", 27,
                          needs=[*cut, *detached, is_set("sq_cancelled", False)],
                          apply=close(RECEIPT, "sq_spared")),
                   choice("[Hand over receipt] You asked for the stamp. There it is.", 31,
                          needs=[*cut, *detached, is_set("sq_cancelled")],
                          apply=close(RECEIPT, "sq_spared")),
                   choice("[Keep receipt] Give me a minute.", 26)),
              line(23, "Well, you can tell him he owes me one. Here's your share. There's room in the van if you need it.", choice("Where do we eat?", 24), choice("Thanks, Bela.")),
              line(24, "Take your ticket to the canteen across the canal. Tell them you're with me. Don't go back for seconds."),
              line(25, "Fair enough. Here, these are yours. I'll take the book up to the post.", choice("Where can I eat?", 24), choice("Good.")),
              line(26, "Bring me the paper when you've made up your mind. I'll be here."),
              line(27, "That's you paid up. If you want a lift in the morning, get in the van before six.", choice("What about food?", 24), choice("All right."),
                   greeting=[is_set("sq_paid"), is_set("sq_van_left", False), is_set("sq_cancelled", False)]),
              line(28, "The van went at six. [short pause] Sorry. I had them wait as long as I could.",
                   choice("What about the canteen?", 24, needs=[carrying(PAY)]), choice("I'll walk."),
                   greeting=[is_set("sq_paid"), is_set("sq_away"), is_set("ds_lift", False)]),
              line(29, "Back on foot? [short pause] Karel wouldn't give his own mother a lift on the way back.",
                   choice("Where do I use my meal ticket?", 24, needs=[carrying(PAY)]), choice("See you, Bela."),
                   greeting=[is_set("ds_lift")]),
              line(30, "Six is six. [short pause] He's tied off the bags. No more passengers.",
                   choice("Where's the canteen?", 24, needs=[carrying(PAY)]), choice("I'll walk."),
                   greeting=[is_set("sq_paid"), is_set("sq_van_left"), is_set("sq_away", False),
                             is_set("sq_cancelled", False)]),
              line(31, "We've nobody to drive the van. Try the footbridge. It comes out by the canteen.",
                   choice("Where do we eat?", 24, needs=[carrying(PAY)]), choice("Thanks, Bela."),
                   greeting=[is_set("sq_paid"), is_set("sq_cancelled")]),
              line(32, "A hot meal. I could use one myself.", offer(), choice("No deal.")),
          ], "What is it?")


def tokens(price):
    return action("item", item="rpm_credits", op=">=", value=price)


def journal(text):
    return action("message", text=en(text))


def house(p):
    from second_draw import METER, porter_offer
    # The locker is not restocked. The note is an optional way to
    # hear about the signal without taking a job at the depot or pumps.
    p.items.append(rpgdata.ItemDef(id="c27_fold", base="note", category="note", name=en("A letter on a tide table"),
                   desc=en("Dried salt in the fold. The return address has been cut out."),
                   text=en("Dad,\n\nThe red coat turned up. Tell Malin she was right about the lining. "
                           "Two knocks on the brass plate, same as always. She won't hear one over that radio.\n\n"
                           "I finally got a bed by a window. When the tide's out I can see the screws on the ships. "
                           "Let the lower one to somebody off the train. Please don't charge them for the view.\n\n"
                           "Anton"),
                   weight=0., value=0, model="models/props_c17/paper01.mdl"))
    event(p, "ls_tide", "when", flag("ls_letter_found"), needs=[carrying("c27_fold")])
    # Each invitation has a source. Apply it to the brush state on
    # first issue and also when returning to a saved copy of this BSP.
    for door, latch in (("ls_dorm", "ls_key"), ("ls_malin", "ls_invited")):
        allowed = [is_set(latch)]
        if door == "ls_malin":
            allowed.append(is_set("sq_listed", False))
        event(p, door+"_key", "when", fire(door, "Unlock"),
              where=LANDING, needs=allowed)
        event(p, door+"_back", "map_enter", fire(door, "Unlock"),
              where=LANDING, needs=allowed, once=False)
    place(p, LANDING, 31, "marker", (259, 542, 182), 0, name="ls_lower", kind="rest",
          conditions=[is_set("ls_key")])
    event(p, "ls_slept", "rest", flag("ls_night"), where=LANDING, target="ls_lower")
    # A dead porter mustn't make the tag useless to a resident.
    event(p, "ls_spare", "use", flag("ls_key"), take(BUNK),
          journal("The number on the tag fits the lock."), where=LANDING, target="ls_dorm",
          needs=[carrying(BUNK), action("alive", target=OSKAR, **{"not": True}), is_set("ls_key", False)])
    event(p, "ls_laundry", "when", fire("ls_water", "PlaySound"), fire("ls_buckets", "Enable"),
          where=LANDING, needs=[is_set("pw_house")])
    event(p, "ls_return_water", "map_enter", fire("ls_buckets", "Enable"),
          fire("ls_water", "PlaySound"), where=LANDING, needs=[is_set("pw_house")], once=False)
    def open_room():
        return [flag("ls_key")]
    def bunk():
        return choice("[Show tag] Lower berth. Six one seven.", 10,
                      needs=[carrying(BUNK), is_set("ls_key", False)], apply=[take(BUNK), *open_room()])
    actor(p, OSKAR, "Oskar", RESIDENTS, "humans/group01/male_02",
          [(LANDING, 11, (214, 478, 5), 180, [])],
          [duty("ls_desk", "Watch the front gate", yaw=180)], [
              line(0, "Wipe your feet. [short pause] Yes, both of them. Have you got a tag?",
                   bunk(),
                   choice("No. Is there a bed going spare?", 11,
                          needs=[carrying(BUNK, False), is_set("ls_key", False)]),
                   choice("The taps are running. About that bed...", 13,
                          needs=[is_set("pw_house"), is_set("ls_key", False), carrying(BUNK, False)],
                          apply=open_room()),
                   porter_offer(),
                   choice("They've posted a unit on the bridge.", 27, needs=[is_set("ld_watch"),
                          action("alive",target=METER)]),
                   choice("Where do I sleep again?", 10, needs=[is_set("ls_key")]),
                   choice("Who's up on the landing?", 21,
                          needs=inspection_conditions()),
                   choice("What did the patrol want?", 23, needs=[is_set("ls_confirm")]),
                   choice("Did you see Malin leave?", 24, needs=escape_conditions()),
                   choice("Does Malin live here?", 20, needs=[is_set("sq_found"), is_set("sq_listed", False)]),
                   choice("Where's the canteen?", 14), choice("Just passing through.")),
              line(10, "Up those steps, door marked bunks. First one on the left as you go in. The box at the foot sticks. Give it a kick.",
                   choice("Any hot water?", 12), choice("Thanks.")),
              line(11, "My boy's out on the coast. You can have his bed if you can get us some water.",
                   choice("What's wrong with the water?", 12), choice("I'll manage.")),
              line(12, "Three flights with a bucket, and now even the tap outside is dry. Ask Emil at the pump house.",
                   choice("Where'll I find him?", 15, needs=[is_set("pw_set", False)],
                          apply=[flag("pw_asked")]),
                   choice("I should go.")),
              line(13, "I heard it come through the pipes. [short pause] Take the lower one, by the door. Bring the sheet down on Friday."),
              line(14, "Straight down to the arch. Turn left before you get outside. Follow the smell."),
              line(15, "Over the bridge. Go in by the big motor. You'll hear him swearing before you see him."),
              line(20, "Round the gallery, past the sheets. She won't open up to just anybody.",
                   choice("I know the signal.", 22), choice("I see.")),
              line(21, "They had a piece of paper with names on it. [short pause] I told them I couldn't read."),
              line(22, "Then you don't need me. And you certainly haven't been asking me questions."),
              line(23, "They asked me for the spare key. [short pause] Funny time to ask. On their way out."),
              line(24, "Wet footprints all the way down to the laundry. [short pause] She got out."),
              line(26, "Lajos? He left a clean sheet for you. [short pause] Don't get used to that. Lower bunk, by the door."),
              line(27, "We've had to bring the washing in. [short pause] They count the shirts. Did you know that?"),
          ], "Still here, are you?")


def dining_room(p):
    from seed_plot import found_fruit, kitchen, pantry, prices
    from second_draw import EMPTY
    from between_blows import canteen, kitchen_lines
    found_fruit(p)
    # Both IDs were already handed out by the tap and the canteen.
    # Keep old stacks useful when a save rolls forward.
    p.items.append(rpgdata.ItemDef(id="rpm_ration", base="generic", category="food",
                   name=en("Wrapped ration"), desc=en("Half a loaf wrapped in yesterday's paper. Restores 10 health."),
                   weight=.26, value=3, model="models/props_junk/garbage_takeoutcarton001a.mdl",
                   stackable=True, heal=10))
    p.items.append(rpgdata.ItemDef(id="rpm_water", base="generic", category="food",
                   name=en("Bottled water"), desc=en("Filled by hand at a street tap. Restores 5 health."),
                   weight=.45, value=2, model="models/props_junk/garbage_plasticbottle001a.mdl",
                   stackable=True, heal=5, return_item=EMPTY))
    p.items.append(rpgdata.ItemDef(id=SOUP, base="generic", category="food", name=en("Bean soup"),
                   desc=en("A little barley, a great many beans. Restores 20 health."), weight=.5, value=4,
                   model="models/city27/mess_tin.mdl", stackable=True, heal=20))
    # Older saves can already have the chit but no departure written.
    # Never move the deadline forward on entry to the canteen.
    event(p, "sq_old_ticket", "when", action("deadline", name="sq_collection", value=6),
          needs=[carrying(PAY), action("var", name="sq_collection", op="==", value=0)])
    event(p, "sq_expiry", "when", flag("sq_van_left"),
          needs=[is_set("sq_paid"), is_set("sq_cancelled", False), action("expired", name="sq_collection")])

    def portion(token):
        return [take(token), give(SOUP), flag("ls_ate")]

    stub = [carrying(STUB)]
    crew = [carrying(PAY), {"type": "expired", "name": "sq_collection", "not": True}]
    def redeem():
        return choice("[Blue stub] One bowl, please.", 11, needs=stub, apply=portion(STUB))
    def cart():
        return choice("[Mail crew ticket] I'm with the evening post.", 12, needs=crew, apply=portion(PAY))
    def buy(price, when):
        return choice(f"[{price} tokens] What can I get for these?", 14, needs=[*when, tokens(price)],
                      apply=[action("money", value=-price), give(SOUP), flag("ls_ate")])

    def heat():
        # Discuss the boiler independently of ration stamps, soup
        # prices and who lives here. One extra bowl per warm outcome.
        unasked = is_set("sw_kitchen", False)
        return [choice("How's the heat upstairs?", node, needs=[unasked, is_set("sw_"+result)],
                       apply=[flag("sw_kitchen")] + ([give(SOUP)] if node != 31 else []))
                for result, node in (("sealed", 30), ("fixed", 31), ("piped", 32))]

    actor(p, HANA, "Hana", RESIDENTS, "humans/group01/female_02",
          [(LANDING, 12, (1024, 357, 5), 180, [])],
          [duty("ls_kitchen", "Serve the line", yaw=180)], [
              line(0, "Did you bring a spoon? [short pause] Oh, don't give me that look. I ask everybody.",
                   choice("Yes, of course.", 10), choice("I haven't got one.", 13),
                   choice("Have you got any water?", 20, needs=[is_set("pw_house", False)]),
                   choice("How's the pressure now?", 21, needs=[is_set("pw_house")]),
                   choice("What time do you close?", 24),
                   pantry(), *heat(), *canteen(), choice("I'm just looking.")),
              line(10, "Then let's see the stub.", redeem(), cart(),
                   choice("[Show expired ticket] I'm a little late.", 16,
                          needs=[carrying(PAY), action("expired", name="sq_collection")]),
                   *prices(buy),
                   choice("I'll come back.")),
              line(11, "Careful. Hottest bit's the tin. [short pause] Funny, I don't see that spoon of yours. Here. Bring it back."),
              line(12, "So that's where that cart got to. I saved you the thick bit at the bottom."),
              line(13, "A token to borrow one. Or drink it out of the bowl like everybody else.",
                   choice("[Blue stub and 1 token] Soup with a spoon, please.", 15,
                          needs=[*stub, tokens(1)], apply=[action("money", value=-1), *portion(STUB)]),
                   choice("The bowl will do.", 10), choice("Maybe later.")),
              line(14, "Same as everyone else. Beans."),
              line(15, "It used to be silver. Or so my mother said. You can eat around the rust."),
              line(16, "They collect those at six. Can't put it in yesterday's count. [short pause] Leave it here anyway.",
                   choice("All right.", 17, needs=[carrying(PAY)], apply=[take(PAY), flag("ls_crust"), give("rpm_ration")]),
                   choice("Keep it? No, thanks.")),
              line(17, "Here. Half my breakfast. Don't let him see you eating it."),
              line(20, "Two buckets for the entire house. And the laundry's got the nerve to ask for one.",
                   choice("Who runs the pump?", 22, needs=[is_set("pw_set", False)], apply=[flag("pw_asked")]),
                   choice("How are you cooking?", 23), choice("I'll let you work.")),
              line(21, "Try the tap outside. Stand back when you open it. I got soaked.",
                   choice("Do we get a discount?", 25, needs=[is_set("gf_deal", False), is_set("gf_seized", False)]),
                   choice("Never mind.")),
              line(22, "Emil. Thin man, looks like he lives in there. Other side of the canal."),
              line(23, "Very slowly. And no seconds."),
              line(24, "When the pot's empty. Post tickets go back at six in the morning. Blue ones keep."),
              line(25, "Three tokens a bowl. Now that I don't have to pay somebody to fetch the water."),
              line(30, "I put my apron on the rail. By the time I went back it was dry. [short pause] Here. Take this upstairs."),
              line(31, "We broke up a desk for the stove. I kept the drawer. You can put your feet in it if you like."),
              line(32, "First the pipes rattled. Then I could smell the soap from the laundry. [short pause] You had a hand in that, didn't you?"),
              *kitchen(), *kitchen_lines(),
          ], "Next, please.")


def unfulfilled(checks):
    """Complement of a conjunction of flag checks, in engine OR order."""
    if not checks or any(c["type"] != "flag" or c.get("or") for c in checks):
        raise ValueError("expected a nonempty list of required flags")
    missed = [is_set(c["name"], bool(c.get("not"))) for c in checks]
    for c in missed[:-1]:
        c["or"] = True
    return missed


def party_line(p):
    import cradle
    # Lev describes the signal. The address comes from the caller, never
    # from hearing Lev's hint. People who double back after control can
    # also find the live line without meeting him. Nothing on this route
    # is required to make sense of the book, the bunk note or Emil.
    # The public phone has no live pair. The pencilled extension is a
    # second way to find the sorting office without inventing a conversation.
    event(p, "ws_extension", "use", journal("No dial tone. Someone underlined Left Luggage twice."),
          where=STATION, target="ws_payphone", needs=[is_set("lg_answered", False)])
    place(p, LUGGAGE, 31, "zone", (-62, 6, -3), size=[526, 203, 142],
          name="lg_exchange", display_name=en("Sorting floor"))
    # Malin is in another BSP. The local alive test cannot see her.
    # Use the same persistent outcomes as the patrol and the landing.
    available = [is_set("ws_through"), is_set("ls_signal", False),
                 is_set("sq_listed", False), is_set("ls_resolved", False),
                 is_set("ls_lost", False), is_set("lg_answered", False)]
    exchange_line(p, available)
    event(p, "lg_ringing", "zone_enter", flag("lg_rang"), fire("lg_bell", "PlaySound"),
          journal("[Telephone rings twice]"), where=LUGGAGE, target="lg_exchange",
          needs=available, once=False)
    # Put the physical fallback first. An answered call changes the
    # conditions for subsequent presses, never its own closing time.
    receive = [*available, is_set("lg_rang")]
    event(p, "lg_quiet", "use", *cradle.raise_handset("lg_handset", cradle.DEAD),
          where=LUGGAGE, target="lg_phone", needs=unfulfilled(receive), once=False)
    event(p, "lg_dead_line", "use",
          journal("No dial tone. Two wires run up to the clock conduit."),
          where=LUGGAGE, target="lg_phone", needs=[is_set("ws_through", False)])
    from luggage import LINE_WORDS
    captions = [fire(f"lg_words{i}", "Display", delay=t)
                for i, (t, _, _) in enumerate(LINE_WORDS)]
    event(p, "lg_receive", "use", flag("lg_answered"), fire("lg_bell", "StopSound"),
          *cradle.raise_handset("lg_handset", cradle.CALL), fire("lg_line", "PlaySound"), *captions,
          where=LUGGAGE, target="lg_phone",
          needs=receive)
    # Do not leave the hook bare if a transition interrupts the sound.
    event(p, "lg_hook", "map_enter", *cradle.put_back("lg_handset", "lg_phone"),
          where=LUGGAGE, needs=[is_set("lg_answered")], once=False)


def exchange_line(p, available):
    """A maintenance pair on the same circuit as the luggage office."""
    from luggage import LINE_WORDS
    import cradle
    from wire_court import JACK, LEVER, PHONE

    test = dict(where=SQUARE, target=JACK)
    call = dict(where=SQUARE, target=PHONE)
    open_pair = [is_set("sq_patched", False)]
    connected = is_set("sq_patched")
    hint = is_set("sq_ring")
    repair = action("skill", name="repair", op=">=", value=30)
    trace = action("stat", name="int", op=">=", value=6)
    event(p, "sq_cut_pair", "use", flag("sq_wires_seen"),
          *cradle.raise_handset("sq_hook", cradle.DEAD),
          journal("The dial is dead. One wire still runs to the switch between the phones."),
          needs=open_pair, once=False, **call)
    event(p, "sq_test_leads", "use", flag("sq_wires_seen"),
          journal("Two wires still tick. Repair 30, Intelligence 6, or learn the signal for parcels."),
          needs=[*open_pair, is_set("sq_ring", False), {**repair, "op": "<"}, {**trace, "op": "<"}],
          once=False, **test)
    # In the server a press evaluates events in order. Ring only after the
    # bridge has closed. Re-testing a connected circuit cannot restart a call.
    latched = fire(JACK, "AddOutput", "spawnflags 1")
    event(p, "sq_patch", "use", flag("sq_patched"), fire(LEVER, "SetAnimation", "Down"), latched,
          fire("sq_pair_click", "PlaySound", delay=.31),
          journal("The clock pair fits the right-hand set."),
          needs=[*open_pair, {**hint, "or": True}, {**repair, "or": True}, trace], **test)
    event(p, "sq_test_ring", "use", fire("sq_pair_bell", "PlaySound", delay=.4),
          needs=[connected, *available], **test)
    # A connected phone with no caller can still be picked up. Keep it
    # on the hook for a pending decision until the player confirms.
    warning = [*inspection_conditions(), is_set("ls_lost", False), is_set("ls_confirm", False)]
    for key, signal, checks in (("sq_no_caller", False, available), ("sq_no_reply", True, warning)):
        event(p, key, "use", *cradle.raise_handset("sq_hook", cradle.DEAD),
              needs=[connected, is_set("ls_signal", signal), *unfulfilled(checks)], once=False, **call)
    event(p, "sq_test_receive", "use", flag("lg_answered"), flag("sq_pair_heard"),
          fire("sq_pair_bell", "StopSound"), fire("sq_pair_bell", "StopSound", delay=.46),
          *cradle.raise_handset("sq_hook", cradle.CALL), fire("sq_pair_line", "PlaySound"),
          *(fire(f"sq_pair_word{i}", "Display", delay=t) for i,(t,_,_) in enumerate(LINE_WORDS)),
          needs=[connected, *available], **call)

    # Calling the address in the surrendered book buys time for one household.
    # Lev can still warn the other addresses. Do not set the district alarm,
    # restore confiscated medicine or undo a patrol's completed inspection.
    event(p, "sq_call_malin", "confirm_use", flag("sq_wire_alarm"),
          *cradle.raise_handset("sq_hook", cradle.WARNING),
          fire("sq_hook_tap", "PlaySound", delay=2.54),
          fire("sq_hook_tap", "PlaySound", delay=2.82),
          journal("You tell her about the book. Two taps on the mouthpiece. She hangs up."),
          prompt="Call Stair C and warn Malin that Civil Protection has her address?",
          needs=[connected, is_set("ls_signal"), *warning], **call)
    event(p, "sq_test_hook", "map_enter", *cradle.put_back("sq_hook", PHONE), latched,
          fire(LEVER, "SetAnimation", "idleDown"),
          where=SQUARE, needs=[connected], once=False)


def two_knocks(p):
    q = model.Quest(LOOP)
    q.title = en("Two Knocks")
    q.desc = en("A woman at Canal Nine knows how to repair relays. Two knocks at the red door.")
    visit = model.Stage()
    visit.title = en("The gallery")
    visit.desc = en("Use the brass plate by the red door facing the courtyard. Malin used to repair electrical relays.")
    visit.objectives = [
        task("flat", "Check on Malin at Stair C.", "cond", "ls_call", checks=[is_set("ls_resolved")]),
    ]
    visit.final = True
    q.stages, q.xp = [visit], 35
    p.quests.append(q)
    p.items.append(rpgdata.ItemDef(id=WIRE, base="generic", category="misc", name=en("Rewound relay"),
                   desc=en("One minute to each line. Fits the middle contactor on the pump switchboard."),
                   weight=.3, value=4, quest=True, model="models/props_lab/tpplug.mdl"))
    for clue in ("sq_found", "lg_answered", "pw_address", "ls_letter_found"):
        event(p, "ls_lead_"+clue, "when", flag("ls_signal"), action("quest_start", quest=LOOP),
              needs=[is_set(clue), is_set("ls_signal", False)])
    # The plate can be pressed first as an experiment. A stranger
    # produces only the first tap. No magic admission from out on the quay.
    event(p, "ls_unknown", "use", journal("No answer. Two scratches on the plate."),
          where=LANDING, target="ls_call", needs=[is_set("ls_signal", False)], once=False)
    event(p, "ls_pattern", "use", fire("ls_knock2", "PlaySound", delay=.32),
          where=LANDING, target="ls_call", needs=[is_set("ls_signal")], once=False)
    event(p, "ls_reply", "use", flag("ls_invited"), journal("The latch clicks."),
          where=LANDING, target="ls_call", needs=[is_set("ls_signal"), is_set("sq_listed", False),
                                                 action("alive", target=MALIN)])
    event(p, "ls_visit", "talk", flag("ls_resolved"), where=LANDING, target=MALIN)
    place(p, LANDING, 21, "prop", (808, -34, 162), 16, name="ls_letter",
          model="models/props_c17/paper01.mdl", conditions=escape_conditions())
    event(p, "ls_evacuated", "use", journal("An envelope is wedged in the door.  L. called. Gone to my brother's."),
          flag("ls_resolved"), flag("ls_gone"), where=LANDING, target="ls_call",
          needs=[*escape_conditions(), is_set("sq_wire_alarm", False)])
    event(p, "ls_wire_evacuated", "use", journal("A note in the jamb.  Heard you. Took the laundry stairs. Going to my brother's."),
          flag("ls_resolved"), flag("ls_gone"), where=LANDING, target="ls_call",
          needs=[*escape_conditions(), is_set("sq_wire_alarm")])
    event(p, "ls_outcome", "when", flag("ls_resolved"), needs=[is_set("ls_clear")])
    event(p, "ls_quiet", "kill", flag("ls_clear"), flag("ls_resolved"), target=CONSTABLE)
    event(p, "ls_end", "kill", flag("ls_resolved"), flag("ls_lost"), target=MALIN)
    event(p, "ls_lock", "map_enter", fire("ls_malin", "Close"), fire("ls_malin", "Lock", delay=1.25),
          where=LANDING, needs=[is_set("sq_listed")], once=False)


def inspection(p):
    # The patrol only finds an occupied address if neither warning got through.
    actor(p, CONSTABLE, "Civil Protection", CONTROL, "police",
          [(LANDING, 14, (676, -90, 164), 178, inspection_conditions())],
          [duty("ls_search", "Check the address", yaw=178)], [
              line(0, "You. Hold it. Confirm the occupant of this room.",
                   choice("[Speech 30] She moved to the yard. Check the shift roll.", 10,
                          needs=[is_set("ls_clear", False), action("skill", name="speech", op=">=", value=30)],
                          apply=[flag("ls_bluff"), reputation(RESIDENTS, 2)]),
                   choice("[Show tag] I'm assigned to the room inside.", 11,
                          needs=[is_set("ls_clear", False), carrying(BUNK)], apply=[flag("ls_bluff")]),
                   choice("The name in the book was Malin.", 12, needs=[is_set("ls_clear", False)],
                          apply=[flag("ls_confirm"), action("money", value=7), reputation(CONTROL, 2),
                                 reputation(RESIDENTS, -3)]),
                   choice("I just got off the train.", 13)),
              line(10, "Dispatch. Update location. Rail depot. Moving to verify.",
                   apply=[flag("ls_clear")]),
              line(11, "Wrong address. Get inside. Stay there.", apply=[flag("ls_clear")]),
              line(12, "Identity confirmed. Log one voluntary contribution. Citizen, move along.",
                   apply=[flag("ls_clear")]),
              line(13, "Then get back downstairs.", greeting=[is_set("ls_clear")]),
          ], "Citizen. Answer.", police=True)


def relay_repair(p):
    owned = [is_set("ls_relay", False), is_set("pw_set", False)]
    def spare():
        return choice("Emil says you used to build relays.", 20, needs=[*owned, is_set("pw_ready")])
    def clean():
        return choice("Your name stayed out of the office.", 14,
                      needs=[is_set("sq_torn"), is_set("ls_warned", False)],
                      apply=[flag("ls_warned"), reputation(RESIDENTS, 2)])
    def remove():
        return choice("[Open book] Help me get these names out.", 12, needs=[carrying(BOOK), is_set("sq_torn", False)],
                      apply=[take(BOOK), give(RECEIPT), flag("sq_torn"), flag("sq_found"),
                             flag("ls_warned"), flag("sq_checked"), reputation(RESIDENTS, 2)])
    def tools():
        return [flag("ls_relay"), give(WIRE)]
    actor(p, MALIN, "Malin", RESIDENTS, "humans/group01/female_07",
          [(LANDING, 13, (862, 250, 165), 250, [is_set("sq_listed", False)])],
          [duty("ls_work", "Keep the front room in sight", yaw=250)], [
              line(0, "Don't say my name out there. [short pause] All right. Come in. Close it behind you.",
                   choice("Whose names are in that book?", 10, needs=[is_set("sq_found")]),
                   remove(), clean(), spare(),
                   choice("I took your call. I thought they'd cut the lines.", 16,
                          needs=[is_set("lg_answered"), is_set("ls_clocks", False)]),
                   choice("What's the second knock for?", 11),
                   choice("I'll go."), apply=[flag("ls_inside")]),
              line(10, "People at the other end of a letter. That used to be all it meant. Now you've got a list of people who know each other.",
                   remove(), clean(), choice("I won't say anything.", 13), choice("Let's leave it.")),
              line(11, "My brother lost his voice at the works. That's how he let me know he was home. [short pause] Everybody does it now.",
                   choice("Where is he?", 15), spare(), choice("I should be going.")),
              line(12, "Hold that end down. There. The man upstairs gets his signature, I get enough paper to light the stove.",
                   spare(), choice("Are we square?", 14), choice("I'll take it back.")),
              line(13, "Neither will the paper. Until somebody reads it."),
              line(14, "Thank you. [short pause] I'd been sleeping in my shoes.", spare(), choice("Get some sleep.")),
              line(15, "I keep sending the letters. The last one came back with somebody else's thumbprint on it."),
              line(16, "They cut the switchboard. [short pause] The clocks still work, don't they? I borrowed a pair of wires.",
                   choice("What's the second knock for?", 11), spare(), choice("I'll keep it to myself."),
                   apply=[flag("ls_clocks")]),
              line(20, "I still do. One of these will run both pumps. What's in it for me?",
                   choice("[Return the gear] You can have the spare pinion.", 22,
                          needs=[carrying(PATCH), *owned], apply=[take(PATCH), *tools()]),
                   choice("[6 tokens] Take this for the wire.", 22,
                          needs=[tokens(6), *owned], apply=[action("money", value=-6), *tools()]),
                   choice("I kept your name out of the office.", 21,
                          needs=[is_set("ls_warned"), *owned], apply=tools()),
                   choice("No deal.")),
              line(21, "We can call it even. The middle switch takes this. There's a slot just behind the handle."),
              line(22, "Push this into the middle switch before you throw it. The smell's just the varnish."),
          ], "Did you lose something?")


def cold_tap(p):
    # Residents lack water this morning. A player can hear about the
    # problem at either address, try the public tap, or fix the leak
    # before hearing Emil's explanation.
    p.items.append(rpgdata.ItemDef(id=PATCH, base="generic", category="misc", name=en("Timer pinion"),
                   desc=en("A six-tooth gear wrapped in oil paper. Fits the timer on the middle contactor."),
                   weight=.1, value=2, quest=True, model="models/props_wasteland/gear02.mdl"))
    place(p, PUMP, 21, "item", (578, 324, -83), 0, name="pw_pinion", classname=PATCH,
          conditions=[is_set("pw_spare", False), is_set("pw_set", False)])
    event(p, "pw_spare", "when", flag("pw_spare"), where=PUMP, needs=[carrying(PATCH)])
    q = model.Quest(COLD)
    q.title = en("Cold Tap")
    q.desc = en("The house on Canal Nine has been living out of buckets since the pumps stopped.")
    air = model.Stage()
    air.title = en("An air lock")
    air.desc = en("The intake door is on the low walk. Follow the sound of the leak. "
                  "Emil's office is upstairs, across from the motors.")
    air.objectives = [
        task("wheel", "Bleed the intake by the red wheel.", "cond", "pw_bleed", checks=[is_set("pw_bleed")]),
        task("permit", "Get the power board released.", "cond", EMIL, checks=[is_set("pw_ready")]),
    ]
    feed = model.Stage()
    feed.title = en("Who gets the water?")
    feed.desc = en("The rail crew needs a full head of water for the wash line. Riser C feeds the tenement. "
                   "The timer can alternate the two, if I can get it working.")
    feed.objectives = [
        task("spare", "Check the parts bin below the board for a pinion.", "cond", "pw_pinion",
             optional=True, checks=[is_set("pw_spare")]),
        task("feed", "On the upper walk, select Yard, Riser C or repair the Tie.", "cond", "pw_tie",
             checks=[is_set("pw_set")]),
    ]
    feed.final = True
    q.stages, q.xp = [air, feed], 65
    p.quests.append(q)
    event(p, "pw_take_job", "when", action("quest_start", quest=COLD), needs=[is_set("pw_asked")])
    event(p, "pw_vent", "use", flag("pw_asked"), flag("pw_bleed"),
          journal("Air out. The office is on the upper level."), where=PUMP, target="pw_bleed")
    # In the absence of the operator the key is by the shift ledger.
    event(p, "pw_office", "when", flag("pw_ready"), journal("The isolator was left unlocked."),
          where=PUMP, needs=[is_set("pw_bleed"), is_set("pw_ready", False),
                             action("alive", target=EMIL, **{"not": True}), action("zone", name="pw_desk")])
    pending = [is_set("pw_set", False), is_set("pw_ready"), is_set("pw_bleed")]
    # Evaluate this first so the event that starts a line cannot
    # immediately print a second message saying the board is locked.
    for tag in ("yard", "tie", "riser"):
        event(p, "pw_held_"+tag, "use", journal("The interlock is in. The lit circuit is carrying the load."),
              where=PUMP, target="pw_"+tag, needs=[is_set("pw_set")], once=False)
        event(p, "pw_locked_"+tag, "use", flag("pw_asked"), journal("Locked out. Check the intake and the duty office."),
              where=PUMP, target="pw_"+tag, needs=[is_set("pw_ready", False)], once=False)

    def select(tag, text, *extra):
        return [flag("pw_set"), flag("pw_"+tag), fire("pw_"+tag+"_release", "Trigger"),
                journal(text), *extra]

    event(p, "pw_feed_yard", "use", *select("yard", "Yard main open. Collect payment from Emil.",
          flag("pw_rail"), reputation(PORTERS, 3), reputation(RESIDENTS, -2)),
          where=PUMP, target="pw_yard", needs=pending)
    event(p, "pw_feed_c", "use", *select("riser", "Water restored to Stair C. Tell the porter.",
          flag("pw_house"), reputation(RESIDENTS, 4), reputation(PORTERS, -2)),
          where=PUMP, target="pw_riser", needs=pending)

    def alternate():
        return select("tie", "Timer running. Both lines will take turns.",
                      flag("pw_house"), flag("pw_rail"), reputation(RESIDENTS, 2), reputation(PORTERS, 1))

    # A canny mechanic can rebuild the mechanical timer. Malin can
    # supply a wound relay for anyone who went to speak to her instead.
    event(p, "pw_no_parts", "use", journal("No drive. Find the gear underneath or ask Malin about a relay."),
          where=PUMP, target="pw_tie", needs=[*pending, carrying(PATCH, False), carrying(WIRE, False)], once=False)
    event(p, "pw_no_skill", "use", journal("Repair 40 needed to fit this gear. Malin may have a spare relay."),
          where=PUMP, target="pw_tie", needs=[*pending, carrying(PATCH), carrying(WIRE, False),
                                              action("skill", name="repair", op="<", value=40)], once=False)
    event(p, "pw_rebuild", "use", take(PATCH), *alternate(), where=PUMP, target="pw_tie",
          needs=[*pending, carrying(PATCH), carrying(WIRE, False), action("skill", name="repair", op=">=", value=40)])
    event(p, "pw_relay", "use", take(WIRE), *alternate(), where=PUMP, target="pw_tie",
          needs=[*pending, carrying(WIRE)])
    # A local visual effect can repeat. Water to carry away is limited
    # to a single fill of the provided bottle, also across save/restore.
    event(p, "n9_off", "use", flag("pw_asked"), journal("No pressure. The pump house is across the bridge."),
          where=NINE, target="n9_tap", needs=[is_set("pw_set", False)], once=False)
    event(p, "n9_cut", "use", journal("The main is feeding the rail yard."), where=NINE, target="n9_tap",
          needs=[is_set("pw_yard")], once=False)
    event(p, "n9_flow", "use", fire("n9_fill", "Trigger"), where=NINE, target="n9_tap",
          needs=[is_set("pw_house")], once=False)
    event(p, "n9_bottle", "use", give("rpm_water"), flag("n9_drink"), where=NINE, target="n9_tap",
          needs=[is_set("pw_house")])


def mechanic(p):
    start = [flag("pw_asked")]
    def route():
        return choice("Where do I bleed the line?", 11, apply=start)
    def board():
        return choice("The hiss stopped. What now?", 20, needs=[is_set("pw_ready", False)],
                      apply=[flag("pw_ready"), *start])
    def pay():
        return choice("The yard's getting water. What about my pay?", 41,
                      needs=[is_set("pw_pay", False)], apply=[flag("pw_pay"), action("money", value=18)])
    def tie():
        return choice("Why not feed both?", 24)
    actor(p, EMIL, "Emil", PORTERS, "humans/group02/male_04",
          [(PUMP, 11, (-416, 273, 6), 325, [])],
          [duty("pw_shift", "Listen to the pump sets", yaw=325)], [
              line(0, "It's that knock again. [short pause] Hear it? There's air in the line. Go down and bleed it.",
                   choice("People are carrying buckets over the bridge.", 10),
                   route(), choice("I don't work here.", 12), choice("I'll leave you to it."), apply=start),
              line(10, "The yard's got a contract. The house hasn't. Guess which one they pay me to look after.",
                   route(), choice("Do I get paid?", 12), choice("Nice arrangement.")),
              line(11, "Take the stairs opposite the bench. Down by the intake there's a red wheel. Open it till the hissing stops."),
              line(12, "Get the yard main running, I'll give you eighteen tokens out of the float.",
                   route(), choice("Find somebody else.")),
              line(19, "Quiet. [short pause] That was you, was it?", board(), choice("I'll be back."),
                   greeting=[is_set("pw_bleed"), is_set("pw_ready", False), is_set("pw_set", False)]),
              line(20, "Up to the board. Left handle, the yard. Once it's in, it stays in.",
                   choice("What's the right one?", 21), tie(), choice("Left. Got it.")),
              line(21, "Riser C. Kitchens, baths, the tap on the quay. Throw that and the yard misses a shift.",
                   tie(), choice("That's my call.")),
              line(22, "Go on, then. I've taken the lock off the board.",
                   choice("Which one was the yard?", 20), choice("How do I get water to the house?", 21),
                   tie(), choice("Right."), greeting=[is_set("pw_ready"), is_set("pw_set", False)]),
              line(24, "The middle handle used to alternate them. Stripped a tooth on the timer. Half pressure's better than none.",
                   choice("Can it be fixed?", 25), choice("One line will do.")),
              line(25, "There's a spare gear under the board. Down on the low walk. Or try Malin. She used to wind relays for us.",
                   apply=[flag("pw_address")]),
              line(31, "They're washing down the yard right now. You'll get your share.", pay(),
                   choice("What about the house?", 35), choice("Later."), greeting=[is_set("pw_yard")]),
              line(32, "I can hear the pipes in the house from here. [short pause] You know whose wages that's coming out of?",
                   choice("At least they can drink.", 36), choice("I'm sorry, Emil."), greeting=[is_set("pw_riser")]),
              line(33, "One minute on, one minute off. Nobody's going to like it. I love it.", pay(),
                   choice("Think it'll hold?", 37), choice("Listen to that."), greeting=[is_set("pw_tie")]),
              line(35, "They'll have to wait for the water cart. Same as yesterday."),
              line(36, "Go and tell the boys on the platform why they got sent home."),
              line(37, "Ask me at the end of the week. Bring a spare pair of socks."),
              line(41, "Eighteen. Count them. If you're one short it's on the floor somewhere."),
          ], "I can hear you. Just.")


def morning_run(p):
    # A place on the roll and the food ticket are separate. Eating at
    # Hana's does not consume the ride. Only the transfer itself can
    # advance the clock, after the receiver has restored the player.
    ready = [is_set("sq_paid"), is_set("sq_van_left", False), is_set("sq_cancelled", False),
             action("var", name="sq_collection", op=">", value=0),
             {"type": "expired", "name": "sq_collection", "not": True}]
    board = choice("[Ride] Wait until 06:00. Arrive at Canal Nine at 06:12.",
                   needs=ready, apply=[fire("rpm_d_ride_mail_travel", "ChangeLevel")])
    # The driver and the van move together on a boundary, not while
    # somebody is standing in the sliding door. A late passenger still
    # gets a refusal on the square after the roll closes.
    home = action("map", value=SQUARE)
    away = action("map", value=DISPATCH)
    driver = actor(p, KAREL, "Karel", PORTERS, "humans/group02/male_05",
          [(SQUARE, 15, (735, 121, -43), 164, [is_set("sq_away", False)]),
           (DISPATCH, 13, (-90, 766, 4), 327, [is_set("ds_parked")])],
          [duty("sq_crew", "Check the crew roll", yaw=164, needs=[home]),
           duty("ds_unload", "Check the seals", yaw=327, needs=[away])], [
              line(0, "Watch your sleeve. That door's liable to take it off. [short pause] You riding with us?",
                   choice("Bela put my name down.", 12, needs=ready),
                   choice("Where are you headed?", 10),
                   choice("Can I get a seat?", 11, needs=[is_set("sq_paid", False)]),
                   choice("I'll walk.")),
              line(10, "Post office. Old tram shed, across the canal. Go over the footbridge and follow the rails to the shutters.",
                   choice("What time do you leave?", 12, needs=ready),
                   choice("Room for one more?", 11, needs=[is_set("sq_paid", False)]),
                   choice("See you there.")),
              line(11, "Crew only. Ask the fellow up by the carts. If he puts you on the roll, I'll find room."),
              line(12, "Six sharp. Takes twelve minutes if the barrier's up. No stops, no ride back. Still coming?",
                   board, choice("No. I've got things to do here.")),
              line(13, "The roll's closed. You'll have to walk it.",
                   greeting=[home, is_set("sq_van_left")]),
              line(14, "Twelve minutes. [short pause] And we didn't lose a wheel this time.",
                   choice("Where do I clock in?", 16), choice("Any chance of a ride back?", 17),
                   choice("Thanks for the lift."), greeting=[away, is_set("ds_lift"), is_set("ds_met", False)],
                   apply=[flag("ds_met")]),
              line(15, "That's the lot. [short pause] Have you seen my pencil?",
                   choice("Who signs for these?", 16), choice("Going back to the square?", 17),
                   choice("Try your pocket."), greeting=[away, is_set("ds_met")]),
              line(16, "Tibor, at the window. He used to drive the tram on this line. Still wears the same shoes."),
              line(17, "Back to the square? No. I've got to take the empties down to freight. Take the footbridge."),
              line(18, "Well, you caught up. [short pause] How was the walk?",
                   choice("Who do I see about work?", 16), choice("Long. Can you take me back?", 17),
                   choice("Fine."), greeting=[away, is_set("ds_lift", False), is_set("ds_met", False)],
                   apply=[flag("ds_met")]),
          ], "Mind the step.")
    driver.actor.shared_vitals = True
    event(p, "ds_ride", "arrival", flag("ds_lift"), flag("sq_van_left"), flag("sq_away"), flag("ds_parked"),
          action("field", target="ds_mail_van_*", op="on"),
          journal("06:12. Canal Nine dispatch. Return to the square on foot."),
          where=DISPATCH, target="rpm_d_ride_mail")
    # The roll can close while the player is still standing beside
    # the van. Move people and collision together between visits.
    event(p, "sq_cancel_run", "kill", flag("sq_cancelled"), where=SQUARE, target=KAREL,
          needs=[is_set("sq_away", False)])
    departed = [is_set("sq_van_left"), is_set("sq_cancelled", False)]
    event(p, "sq_no_van", "map_enter", flag("sq_away"), action("field", target="sq_mail_van_*", op="off"),
          where=SQUARE, needs=departed, once=False)
    event(p, "ds_vehicle", "map_enter", flag("sq_away"), flag("ds_parked"),
          action("field", target="ds_mail_van_*", op="on"),
          where=DISPATCH, needs=departed, once=False)


def unclaimed(p):
    """Return, deliver privately, or use Lev's unofficial address."""
    p.items.append(rpgdata.ItemDef(id=LETTER, base="note", category="note",
                   name=en("Letter for Rosa Kadar"),
                   desc=en("The envelope has already been steamed open. Four different return stamps."),
                   text=en("Rosa,\n\nI'm on late bags again. The old sorting room has a line on the floor "
                           "where our kitchen used to be. I found Mother's little blue tiles under the boards.\n\n"
                           "If you get this, send a button from that coat. No message or address. "
                           "I just want to know you made it across.\n\nEszter\n\n"
                           "In pencil on the envelope\n"
                           "R. Kadar. Try the wash house through Stair C. Leave at the stand if she's gone."),
                   model="models/props_c17/paper01.mdl", quest=True, weight=0., value=0))
    q = model.Quest(LOST_POST)
    q.title = en("No Such Number")
    q.desc = en("A letter has come back to the tram shed four times. Someone at the freight yard is waiting for an answer.")
    find = model.Stage()
    find.title = en("The returns desk")
    find.desc = en("Find the open letter on the desk behind the upstairs window. "
                   "The steps by the counter lead to the gallery. The old inspection trench runs under the gate.")
    find.objectives = [
        task("letter", "Collect the fourth return from Records.", "cond", "ds_letter",
             checks=[is_set("ds_found")])]
    send = model.Stage()
    send.title = en("A button from a coat")
    send.desc = en("Rosa works in the laundry off Stair C. Lev takes private letters at his kiosk on the square. "
                   "I can also hand this back at the counter or file it in the red return box. "
                   "The district office gets a copy of every address on a paid return.")
    send.objectives = [
        task("home", "Ask Rosa in the laundry what she wants.", "cond", ROSA,
             optional=True, checks=[is_set("ds_asked")]),
        task("choice", "Deliver to Rosa, leave with Lev or file with the post.", "cond",
             checks=[is_set("ds_closed")])]
    send.final = True
    q.stages = [find, send]
    q.xp = 60
    p.quests.append(q)
    place(p, DISPATCH, 21, "item", (177, -756, 188), 82,
          name="ds_letter", classname=LETTER, conditions=[is_set("ds_found", False)])
    # Getting in early through the maintenance trench must not require
    # a living clerk or a quest already active in the journal.
    event(p, "ds_pickup", "when", flag("ds_found"), where=DISPATCH, needs=[carrying(LETTER)])
    event(p, "ds_job", "when", flag("ds_hired"), action("quest_start", quest=LOST_POST),
          needs=[is_set("ds_found"), is_set("ds_hired", False)])
    # Give the summons time to travel. Rosa cannot appear in front of
    # the player at the instant the envelope goes into the box.
    event(p, "ds_summons", "map_leave", flag("ds_called"), where=DISPATCH,
          target=NINE, needs=[is_set("ds_filed")])
    event(p, "ds_shortcut", "use", flag("ds_open"), where=DISPATCH, target="ds_exit")
    event(p, "ds_reopen", "map_enter", fire("ds_release", "Trigger"),
          where=DISPATCH, needs=[is_set("ds_open")], once=False)
    # The second press belongs to this object and this visit. Nothing in a
    # save slot authorises a paid return, even if the warning was visible.
    event(p, "ds_file", "confirm_use", *settle_letter("ds_filed"),
          journal("Return registered. The address goes to the district office."),
          where=DISPATCH, target="ds_box", needs=letter_in_hand(),
          prompt="Give the district Rosa's address for nine tokens?")
    event(p, "ds_empty", "use", journal("Paid returns. Every address will be copied."),
          where=DISPATCH, target="ds_box", needs=[carrying(LETTER, False), is_set("ds_closed", False)],
          once=False)


def letter_in_hand():
    return [carrying(LETTER), is_set("ds_closed", False)]


def settle_letter(result):
    end = [take(LETTER), flag("ds_found"), flag("ds_closed"), flag(result)]
    if result == "ds_filed":
        end += [action("money", value=9), reputation(CONTROL, 1), reputation(PORTERS, 2),
                reputation(RESIDENTS, -2)]
    elif result == "ds_private":
        end += [flag("ls_key"), reputation(RESIDENTS, 3)]
    elif result == "ds_kiosk":
        end += [flag("sq_cot"), reputation(RESIDENTS, 1)]
    return end


def returns_counter(p):
    # A paid worker can use the stairs. The public may talk their way
    # past the counter or look for the tug of air below the decking.
    free = [is_set("ds_closed", False)]
    offer = [is_set("ds_hired", False), is_set("ds_found", False), *free]
    locked = [is_set("ds_open", False), *free]
    def file():
        return choice("What if I can't deliver it?", 20, needs=letter_in_hand())
    def open_gate():
        return [flag("ds_open"), fire("ds_release", "Trigger")]

    actor(p, TIBOR, "Tibor", PORTERS, "humans/group02/male_06",
          [(DISPATCH, 11, (246, 440, 5), 90, [])],
          [duty("ds_returns", "Clear the returns", yaw=90)], [
              line(0, "Returns go on the left. [short pause] Oh. I thought you had a parcel.",
                   choice("I came in with the morning crew.", 14, needs=[is_set("ds_lift"), *locked]),
                   choice("What are you sorting?", 10, needs=offer),
                   choice("I'm looking for the letter.", 12,
                          needs=[is_set("ds_hired"), is_set("ds_found", False), *free]),
                   choice("[Show envelope] Four stamps. Same name.", 16, needs=letter_in_hand()),
                   file(), choice("Just passing through.")),
              line(10, "The ones that come back. There's one upstairs I've had four times. Every time I put it out she moves again.",
                   choice("Who keeps moving?", 11), choice("Then stop sending it.")),
              line(11, "Rosa Kadar. If you see her, tell her to write to her sister. Better yet, take the thing yourself.",
                   choice("I'll see if I can find her.", 12, needs=offer,
                          apply=[flag("ds_hired"), action("quest_start", quest=LOST_POST)]),
                   choice("I don't carry other people's letters.")),
              line(12, "Look through the window up there. It's the one on the desk. Mind the hole in the floor.",
                   choice("[Rail crew] Bela put me on the roll. Open up.", 13,
                          needs=[*locked, is_set("sq_paid")], apply=open_gate()),
                   choice("[Speech 30] Holding the letter makes this your fifth return.", 13,
                          needs=[*locked, is_set("sq_paid", False),
                                 action("skill", name="speech", op=">=", value=30)], apply=open_gate()),
                   choice("How do I get upstairs?", 15, needs=locked),
                   choice("I'll have a look.")),
              line(13, "Go on, then. You've got the run of the place."),
              line(14, "You're early for sorting. Here, I'll let you through.",
                   choice("Any work going?", 10, needs=offer), file(), choice("Thanks."),
                   apply=open_gate()),
              line(15, "Crew only past the gate. [short pause] If you see my wrench down in the pit, leave it on the other side."),
              line(16, "That's the one. The wash house is off the courtyard, through Stair C. I never catch her there.",
                   file(), choice("I'll try the laundry.")),
              line(20, "Nine tokens if you file it. Her new address goes in the district ledger. Then they send for her.",
                   choice("[Register the laundry] Put it on the record.", 21, needs=letter_in_hand(),
                          apply=settle_letter("ds_filed")),
                   choice("She can decide that for herself.")),
              line(21, "Copy for the district, copy for me. [short pause] Here. Nine."),
              line(22, "One less for the tray. Come back when you've got a cart.",
                   greeting=[is_set("ds_closed")]),
          ], "Have you got it?")


def laundress(p):
    # A filed form sends Rosa to the depot. Stop offering the job once
    # she has accepted the letter, even on a restored copy of Stair C.
    rosa = actor(p, ROSA, "Rosa Kadar", RESIDENTS, "humans/group01/female_01",
          [(LANDING, 16, (-337, 76, 5), 279, [is_set("ds_called", False)]),
           (DISPATCH, 12, (276, 712, 5), 255, [is_set("ds_called")])],
          [duty("ds_wash", "Wait by the dryer", yaw=279, needs=[is_set("ds_called", False)]),
           duty("ds_queue", "Report at dispatch", yaw=255, needs=[is_set("ds_called")])], [
              line(0, "I've had four beds in six weeks. [short pause] If you're here about this one, I'm paid up till Monday.",
                   choice("Do you know someone called Eszter?", 10, needs=letter_in_hand()),
                   choice("Any word from your sister?", 16, needs=[is_set("ds_kiosk")]),
                   choice("Why so many beds?", 11), choice("Sorry. Wrong person.")),
              line(10, "My sister. [short pause] Is that her writing? Let me see.",
                   choice("[Give letter] She wants a button off your coat.", 12, needs=letter_in_hand(),
                          apply=settle_letter("ds_private")),
                   choice("I could register this address at the post.", 13),
                   choice("Give me a moment."), apply=[flag("ds_asked")]),
              line(11, "I take in washing. You start getting regular work and they change your block. It's quite a system.",
                   choice("A letter came back for you.", 10, needs=letter_in_hand()),
                   choice("I'll let you work.")),
              line(12, "She sewed them on for me. [short pause] I can spare one. Take the lower bunk if you need it. I'll speak to Oskar."),
              line(13, "If you do, they'll send for me again. I've just got the machines working.",
                   choice("[Give letter] All right. I'll leave this with you.", 12, needs=letter_in_hand(),
                          apply=settle_letter("ds_private")),
                   choice("I'll think about it.")),
              line(14, "They pulled me off my shift for one envelope. I suppose I ought to thank you.",
                   greeting=[is_set("ds_called")]),
              line(15, "I sent the button. [short pause] A blue one. She'll know.", greeting=[is_set("ds_private")]),
              line(16, "Lev slipped it inside a newspaper. I didn't know he still had any."),
          ], "Yes?")
    rosa.actor.shared_vitals = True


def winding_room(p):
    """An optional source of medicine even before the chemist opens.

    The street control tests the player. Reaching the internal pull cord
    through the partly raised gate works regardless of skills or jobs.
    Both actions latch the same sheet across returns to the square.
    """
    opened = is_set("sq_raised")
    shut = is_set("sq_raised", False)
    event(p, "sq_dead_fuse", "use",
          journal("Burnt contact. Repair 30, or try the low gate under the bridge."),
          target="sq_fuse", where=SQUARE, once=False,
          needs=[shut, action("skill", name="repair", op="<", value=30)])
    event(p, "sq_rewire", "use", fire("sq_winding", "Open"), flag("sq_raised"),
          flag("sq_rewired"), journal("You bridge the burnt contact. The motor catches."),
          target="sq_fuse", where=SQUARE,
          needs=[shut, action("skill", name="repair", op=">=", value=30)])
    event(p, "sq_release", "use", fire("sq_winding", "Open"), flag("sq_raised"),
          flag("sq_inside"), target="sq_pull", where=SQUARE, needs=[shut])
    # Open is idempotent. Never toggle a gate over a returning passenger.
    event(p, "sq_reopen", "map_enter", fire("sq_winding", "Open"),
          where=SQUARE, once=False, needs=[opened])
    # This is ordinary aid, usable in the world or at Zora's desk. A
    # purchase elsewhere must not mark this particular first-aid box looted.
    event(p, "sq_used_kit", "use", journal("Empty. Only the gauze is left."),
          target="sq_bandage", where=SQUARE, needs=[is_set("sq_vial")], once=False)
    event(p, "sq_dressing_tray", "map_enter", fire("sq_cover", "Open"),
          where=SQUARE, once=False, needs=[is_set("sq_vial")])
    event(p, "sq_last_vial", "confirm_use", give("item_healthvial"), flag("sq_vial"),
          fire("sq_cover", "Open"),
          target="sq_bandage", where=SQUARE, needs=[is_set("sq_vial", False)],
          prompt="One sealed vial under a roll of gauze. Take it?")


def returns_window(p):
    """The empty container exists only after a dose actually restored health."""
    p.items.append(rpgdata.ItemDef(id="item_healthvial", category="aid", name=en("Health vial"),
                   desc=en("Restores 10 health. Keep the empty glass for the chemist."),
                   model="models/healthvial.mdl", value=5, weight=.2, heal=10, return_item=GLASS))
    p.items.append(rpgdata.ItemDef(id=GLASS, base="generic", category="misc", name=en("Empty vial"),
                   desc=en("The chemist on West Station Square returns one token per vial. "
                           "Look for the blue plate by the drawer."),
                   model="models/props_junk/garbage_glassbottle001a.mdl",
                   value=0, weight=.04, stackable=True))
    open_now = [is_set("rx_clinic"), is_set("rx_dead", False), is_set("rx_seized", False)]
    closed = [{**is_set("rx_clinic", False), "or": True}, {**is_set("rx_dead"), "or": True}, is_set("rx_seized")]
    # Reset both states explicitly. A previously open drawer can be saved
    # in the square when the case is seized inside the dispensary.
    event(p, "rx_take_glass", "map_enter", fire("rx_slot", "Unlock"), fire("rx_deposit", "Enable"),
          where=SQUARE, needs=open_now, once=False)
    event(p, "rx_slot_shut", "map_enter", fire("rx_slot", "Lock"), fire("rx_deposit", "Disable"),
          where=SQUARE, needs=closed, once=False)
    event(p, "rx_slot_bolt", "use", journal("The drawer is bolted from inside."),
          where=SQUARE, target="rx_slot", needs=closed, once=False)
    # Use events run in declaration order. Test empty hands before
    # consuming the last vial to avoid showing two messages per press.
    event(p, "rx_slot_price", "use", journal("One token for an empty medicine vial."),
          where=SQUARE, target="rx_slot", needs=[*open_now, carrying(GLASS, False)], once=False)
    event(p, "rx_refund", "use", take(GLASS), fire("rx_glass_sound", "PlaySound"),
          action("money", value=1), where=SQUARE, target="rx_slot",
          needs=[*open_now, carrying(GLASS)], once=False)


def under_counter(p):
    """Two entrances to safety, and a separate decision about the stock."""
    q = model.Quest(CASE)
    q.title = en("Under the Counter")
    q.desc = en("A headcrab has got into the closed chemist's on West Station Square. "
                "The man behind the dispensary grille is alive.")
    rescue = model.Stage()
    rescue.title = en("On the wrong side")
    rescue.desc = en("Get Barta out through the yard shutters. Carry the battery from the bench under the tin roof "
                     "to the yellow tray or bridge the switch with Repair 35. "
                     "The brass latch in the passage leads straight to the headcrab. There's a pipe opposite.")
    rescue.objectives = [
        task("listen", "Ask the woman upstairs what happened.", "cond", LIDA,
             optional=True, checks=[is_set("rx_talked")]),
        task("free", "Open the back shutters or clear the shop.", "cond", checks=[is_set("rx_free")])]
    stock = model.Stage()
    stock.title = en("First refusal")
    stock.desc = en("Barta keeps the supplies behind the small barred window. "
                    "He won't see patients here while the headcrab is loose.")
    stock.objectives = [
        task("keep", "Decide with Barta what to do next.", "cond", BARTA, checks=[is_set("rx_decided")])]
    stock.final = True
    q.stages, q.xp = [rescue, stock], 65
    q.fail_on_kill = [BARTA]
    p.quests.append(q)
    # Lay the pipe along the bench at rest. Dropping it upright lets it
    # bounce off the near edge and settle with its pickup centre in the wood.
    place(p, CHEMIST, 22, "item", (251, 246, 40), angles=[-71.7, -5.4, 95.5],
          name="rx_pipe", classname="weapon_rpm_pipe")
    event(p, "rx_death", "kill", flag("rx_dead"), fire("rx_night_bell", "Disable"),
          where=CHEMIST, target=BARTA)
    event(p, "rx_job", "when", action("quest_start", quest=CASE),
          needs=[is_set("rx_asked"), is_set("rx_dead", False)])
    # Two doors are never unlocked by the same key. The safe yard route
    # still leaves a live creature and the side door closed.
    event(p, "rx_risk", "confirm_use", flag("rx_asked"), flag("rx_loose"),
          fire("rx_unbolt", "Trigger"), fire("rx_crab", "Wake", delay=.15),
          target="rx_latch", where=CHEMIST,
          needs=[is_set("rx_clear", False), is_set("rx_loose", False)],
          prompt="Open the shop and let the headcrab out?")
    event(p, "rx_crab_out", "map_enter", fire("rx_unbolt", "Trigger"), fire("rx_crab", "Wake", delay=.15),
          where=CHEMIST, needs=[is_set("rx_loose"), is_set("rx_clear", False)], once=False)
    event(p, "rx_fight", "kill", flag("rx_asked"), flag("rx_free"), flag("rx_clear"),
          fire("rx_clear", "Trigger"), journal("The grille inside the chemist's is open."),
          target="rx_crab", where=CHEMIST)
    event(p, "rx_safe", "map_enter", fire("rx_clear", "Trigger"), where=CHEMIST,
          needs=[is_set("rx_clear")], once=False)
    # The case may be settled through the shop before anyone touches the
    # battery. Keep both shortcuts available after the quest has ended.
    def powered(relay):
        return [flag("rx_asked"), flag("rx_free"), flag("rx_power"),
                fire(relay, "Trigger"), journal("The yard shutters are opening.")]
    dark = [is_set("rx_power", False)]
    event(p, "rx_cell", "signal", *powered("rx_current"), target="rx_contact", where=CHEMIST, needs=dark)
    event(p, "rx_repair", "use", *powered("rx_manual"), flag("rx_bypass"), target="rx_bridge", where=CHEMIST,
          needs=[*dark, action("skill", name="repair", op=">=", value=35)])
    event(p, "rx_empty", "use", flag("rx_asked"),
          journal("No power. Bring the battery from under the tin roof or bridge the switch with Repair 35."),
          target="rx_bridge", where=CHEMIST, needs=[*dark, action("skill", name="repair", op="<", value=35)],
          once=False)
    event(p, "rx_back_up", "map_enter", fire("rx_current", "Trigger"),
          where=CHEMIST, needs=[is_set("rx_power"), is_set("rx_bypass", False)], once=False)
    event(p, "rx_manual_up", "map_enter", fire("rx_manual", "Trigger"),
          where=CHEMIST, needs=[is_set("rx_bypass")], once=False)
    event(p, "rx_exit", "use", flag("rx_unlocked"), target="rpm_d_dispense_use", where=CHEMIST)
    event(p, "rx_front", "map_enter", fire("rpm_d_dispense_use", "Unlock"), where=SQUARE,
          needs=[is_set("rx_unlocked")], once=False)
    # The first local search settles the fate of the medicine. Warning
    # the houses afterwards cannot retroactively undo a confiscation.
    event(p, "rx_search", "map_enter", flag("rx_seized"), where=CHEMIST,
          needs=[is_set("sq_listed"), is_set("sq_alarm", False), is_set("rx_hidden", False)])
    event(p, "rx_hide", "map_enter", flag("rx_hidden"), where=CHEMIST,
          needs=[is_set("sq_listed"), is_set("sq_alarm"), is_set("rx_seized", False)])
    event(p, "rx_receipt", "map_enter", fire("rx_seal", "Enable"), fire("rx_night_bell", "Disable"),
          fire("rx_reserve", "Disable"), where=CHEMIST,
          needs=[is_set("rx_seized")], once=False)
    event(p, "rx_no_case", "map_enter", fire("rx_reserve", "Disable"),
          where=CHEMIST, needs=[is_set("rx_decided"), is_set("rx_clinic", False)], once=False)
    event(p, "rx_sign", "map_enter", fire("rx_night_bell", "Enable"), where=CHEMIST,
          needs=[is_set("rx_clinic"), is_set("rx_seized", False), is_set("rx_dead", False)], once=False)


def upstairs_neighbour(p):
    risk = [is_set("rx_clear", False)]
    shut = [is_set("rx_power", False)]
    def yard():
        return choice("Can I get him out without going in?", 12, needs=shut)
    def fight():
        return choice("I'll deal with it. How do I get in?", 13, needs=risk)
    def news():
        return [
            choice("Did you see the man in the back room?", 15,
                   needs=[is_set("rx_free"), is_set("rx_dead", False)]),
            choice("Where did it come from?", 14),
            choice("Has anyone been round with a list?", 16, needs=[is_set("rx_seized")]),
            choice("The kiosk tried to warn you.", 17, needs=[is_set("rx_hidden")]),
            choice("He's seeing people again.", 18,
                   needs=[is_set("rx_clinic"), is_set("rx_seized", False), is_set("rx_dead", False)]),
            choice("I'll go.")]
    actor(p, LIDA, "Lida", RESIDENTS, "humans/group01/female_03",
          [(CHEMIST, 11, (-358, 163, 165), 338, [])],
          [duty("rx_wait", "Stay clear of the shop windows", yaw=338)], [
              line(0, "Keep your voice down. I can hear the till from here.",
                   choice("Something is moving downstairs.", 10, needs=risk),
                   choice("What's in there?", 11, needs=risk),
                   *news(), apply=[flag("rx_asked"), flag("rx_talked")]),
              line(10, "Did you hear that? [short pause] That's the till. Every time it jumps on the counter, the drawer comes out.",
                   choice("What is it?", 11), choice("I'll look.")),
              line(11, "A headcrab. It came in with the empties. I ran. Barta got the grille down, but he's on the wrong side of it.",
                   yard(), fight(), choice("Where did the boxes come from?", 14), choice("Stay up here.")),
              line(12, "There's a battery on the bench under the tin roof. Put it in the yellow tray by the back shutters. He'll hear the motor.", fight(), choice("I'll try that.")),
              line(13, "There's a pipe by the stairs. The brass switch opens the side door. [short pause] If you miss, run towards the street. Don't bring it up here.", yard(), choice("Stay here.")),
              line(14, "We used to take the boxes back up to the hospital. Now we've got orders to leave them outside the fence.", yard(), fight(), choice("Thanks.")),
              line(15, "He still won't let me count the bottles. Says we're short one. [short pause] I know. I threw it at the thing."),
              line(16, "They turned out the bed and took the tin. Even the little silver scissors that were in it."),
              line(17, "Lev got through in time. I've spent all morning sewing packets into the lining of that coat."),
              line(18, "He'd do that sometimes. Turn the sign round to closed, and keep seeing people till the last tram."),
              line(19, "I'll finish the inventory. [short pause] You can go now.",
                   greeting=[is_set("rx_dead")]),
              line(20, "Funny. I got used to that drawer banging. [short pause] I keep waiting for it.",
                   *news(), greeting=[is_set("rx_clear"), is_set("rx_dead", False)],
                   apply=[flag("rx_talked")]),
              line(21, "You opened the side door? [short pause] Please tell me you know what you're doing.",
                   yard(), *news(), greeting=[is_set("rx_loose"), *risk, is_set("rx_dead", False)],
                   apply=[flag("rx_talked")]),
          ], "Still here?")


def dispensary(p):
    available = [is_set("rx_free"), is_set("rx_decided", False)]
    sealed = is_set("rx_seized")
    intact = is_set("rx_seized", False)
    service = [is_set("rx_clinic"), intact]
    patient = [*available, intact, is_set("rx_no_clerk", False), is_set("rx_hand", False)]
    def settle(result):
        actions = [flag("rx_decided"), flag(result)]
        if result != "rx_clinic":
            actions.append(fire("rx_reserve", "Disable"))
        return actions
    def supply():
        return choice("How much for a vial?", 30, needs=service)
    actor(p, BARTA, "Gabor Barta", RESIDENTS, "humans/group01/male_01",
          [(CHEMIST, 12, (-275, 99, 5), 226, [])],
          [duty("rx_dispense", "Guard the dispensary", yaw=226)], [
              line(0, "Coming through that way? [short pause] Mind the glass. I've got enough to do without stitching you up as well.",
                   choice("Can you get out?", 33, needs=[is_set("rx_free", False)]),
                   choice("You're safe. What can you spare?", 20, needs=[*available, intact]),
                   choice("How did you get trapped?", 10),
                   choice("I've seen your name in a delivery book.", 11, needs=[is_set("sq_found")]),
                   choice("Was the warning any use?", 12, needs=[is_set("rx_hidden")]),
                   choice("Who did this?", 13, needs=[sealed]),
                   choice("You've nothing left here. Let's settle up.", 25, needs=[*available, sealed],
                          apply=[*settle("rx_paid"), action("money", value=8)]),
                   supply(),
                   choice("Are you still seeing people?", 32, needs=[is_set("rx_clinic"), sealed]),
                   choice("I'll let you work."), apply=[flag("rx_asked")]),
              line(10, "Lida swears she got the grille down. She did. [short pause] If I'd been another inch to the right, I'd be a very poor pianist."),
              line(11, "Cart three? My name's in the back, in pencil. Two boxes a week. [short pause] Until last Tuesday."),
              line(12, "The boy from the kiosk got word to us. What mattered was upstairs by the time they came."),
              line(13, "They read me the address. Right down to the spelling mistake. [short pause] Took everything in the cabinet."),
              line(20, "One field case. I can make that last the whole street a week, or I can give it to you. Your call.",
                   choice("[Leave the case] Open up again, quietly.", 22, needs=[*available, intact, is_set("rx_clear")],
                          apply=[*settle("rx_clinic"), reputation(RESIDENTS, 3), fire("rx_night_bell", "Enable")]),
                   choice("Could you treat people here?", 26, needs=[is_set("rx_clear", False)]),
                   choice("[Send the case] The clerk at Window Two needs help.", 23,
                          needs=patient,
                          apply=[*settle("rx_zora"), reputation(RESIDENTS, 2)]),
                   choice("[Medicine 35] Pack a dressing for Zora. I'll take the rest.", 24,
                          needs=[*patient,
                                 action("skill", name="medicine", op=">=", value=35)],
                          apply=[*settle("rx_zora"), flag("rx_split"), give("item_healthvial"), reputation(RESIDENTS, 2)]),
                   choice("[Take the case] I need it myself.", 21, needs=[*available, intact],
                          apply=[*settle("rx_kept"), give("item_healthkit")]),
                   choice("Leave it here for now.")),
              line(21, "Under your coat, then. Bright white box like that, they can see it from the tower."),
              line(22, "Good. From tomorrow the people on this street will know which door to knock on. You get the old rate.", supply(), choice("Take care.")),
              line(23, "Zora? [short pause] She signs two hundred names a day with that hand. I'll take it over."),
              line(24, "You know your way around one of these. Leave me the two little packets for her. Take the vial."),
              line(25, "I kept the change in my shoe. It's all I've got. [short pause] Sorry about the smell."),
              line(26, "Sorry. I'm keeping the shutters down till that's dead. It can get through a gap the size of my fist."),
              line(30, "Six for a vial. Empty ones back to me, please. They count those too.",
                   choice("[6 tokens] I'll take one.", 31, needs=[*service, tokens(6)],
                          apply=[action("money", value=-6), give("item_healthvial")]),
                   choice("Another time.")),
              line(31, "There you are. Try to keep the label dry."),
              line(32, "You'll have to come back. I don't have anything left that I'd give another human being."),
              line(33, "Listen. The side entrance leads straight into the shop. You'll want the back shutters, out in the yard."),
              line(40, "I'm here to finish the ledger. [short pause] I'll have to turn people away at the door.",
                   choice("Who came for the supplies?", 13, needs=[sealed]),
                   choice("I'll go."),
                   greeting=[is_set("rx_decided"), {**is_set("rx_clinic", False), "or": True}, sealed]),
              line(41, "I've already had two people in from the square. Word gets round.",
                   supply(), choice("How did you get trapped?", 10),
                   choice("I'll let you work."), greeting=service),
          ], "Let's have a look.")
    event(p, "rx_no_clerk", "kill", flag("rx_no_clerk"), where=STATION, target=ZORA)


def districts(p):
    # First matching display name wins in the save browser. Keep local
    # rooms ahead of the larger ground-level and district footprints.
    for cell, rid, tag, title, foot, span in (
        (CHEMIST, 41, "rx_back_room", "Dispensary", (-328, 70, -2), [176, 124, 136]),
        (WASH, 41, "gw_issue", "Wash house counter", (0, -460, -4), [1280, 350, 208]),
        (WASH, 42, "gw_drying", "Drying room", (332, 280, -4), [570, 630, 220]),
        (WASH, 49, "gw_wash", "Municipal wash house", (0, 0, -20), [1344, 1344, 536]),
        (INDUSTRIAL, 41, "gw_stop", "Works platform", (-1064, -1248, -96), [256, 2156, 320]),
        (INDUSTRIAL, 42, "gw_weigh", "Weighing yard", (230, -1128, -12), [2403, 1234, 296]),
        (INDUSTRIAL, 43, "gw_tower", "Water tower", (542, 1184, -64), [1164, 894, 864]),
        (INDUSTRIAL, 44, "gf_house", "Railway gardens", (8185, -595, -86), [925, 848, 471]),
        (INDUSTRIAL, 45, "gf_top", "Settling pond", (5560, 3655, -280), [3040, 3450, 905]),
        (INDUSTRIAL, 46, "gf_rail", "Sorting tracks", (10772, 4607, 45), [2352, 2176, 435]),
        (INDUSTRIAL, 47, "gf_line", "Power line", (6572, -1477, -204), [7352, 3808, 843]),
        (INDUSTRIAL, 48, "gf_road", "Old coke road", (6790, 2117, -415), [8540, 13344, 1456]),
        (INDUSTRIAL, 49, "gw_yard", "Municipal gasworks", (0, 0, -512), [5408, 5010, 2056]),
        (ROAD, 41, "es_cut", "Freight underpass", (-14343, 5272, 52), [2472, 2418, 525]),
        (ROAD, 42, "es_clear", "Lineman's clearing", (-9614, 4664, 28), [1910, 1856, 730]),
        (ROAD, 43, "es_fork", "Works junction", (-68, 4210, -151), [1986, 2060, 605]),
        (ROAD, 44, "es_gate", "East checkpoint", (514, -11936, -52), [3320, 3480, 832]),
        (ROAD, 45, "es_field", "South meadows", (6400, 4734, -125), [7992, 6210, 1238]),
        (ROAD, 46, "es_drain", "Drainage walk", (-4656, -2970, -240), [3776, 8690, 1046]),
        (ROAD, 47, "es_coke", "Freight road", (-6678, 5632, -432), [13246, 5280, 1872]),
        (ROAD, 48, "es_tip", "Quarry siding", (12600, -3370, 82), [3100, 2520, 1100]),
        (ROAD, 49, "es_outer", "East road", (0, 0, -512), [31036, 29236, 2816]),
        (CHEMIST, 42, "rx_sales", "Chemist", (-146, 180, -3), [540, 344, 141]),
        (CHEMIST, 43, "rx_upper", "Rooms above the chemist", (-73, 180, 158), [684, 344, 148]),
        (CHEMIST, 44, "rx_yard", "Boiler yard", (0, -283, -9), [832, 550, 280]),
        (CHEMIST, 49, "rx_main", "Chemist's passage", (0, -105, -22), [840, 942, 362]),
        (DISPATCH, 41, "ds_records", "Records", (206, -770, 139), [330, 361, 140]),
        (DISPATCH, 42, "ds_trench", "Inspection pit", (0, -302, -96), [68, 1080, 97]),
        (DISPATCH, 43, "ds_store", "Sorting floor", (0, -673, 0), [745, 550, 129]),
        (DISPATCH, 49, "ds_main", "West Parcels", (0, 42, -104), [820, 2140, 518]),
        (PUMP, 41, "pw_desk", "Duty office", (-428, 247, 0), [232, 386, 176]),
        (PUMP, 42, "pw_well", "Intake", (148, -137, -128), [1384, 1154, 104]),
        (PUMP, 49, "pw_main", "Pump house", (148, -137, -136), [1550, 1300, 532]),
        (LANDING, 41, "ls_canteen", "Canteen", (804, 324, 0), [744, 652, 128]),
        (LANDING, 42, "ls_bunks", "Bunk room", (407, 442, 160), [458, 418, 172]),
        (LANDING, 43, "ls_flat", "Front room", (915, 325, 160), [522, 650, 172]),
        (LANDING, 44, "ls_court", "Laundry yard", (259, -435, -8), [1762, 822, 144]),
        (LANDING, 49, "ls_stairs", "Stair C", (245, -130, -56), [2070, 1720, 620]),
        (NINE, 41, "n9_span", "Canal bridge", (440, 0, -48), [256, 1088, 186]),
        (NINE, 49, "n9_quay", "Canal Nine", (0, 0, -312), [5100, 3880, 1600]),
        (SQUARE, 41, "sq_kiosk", "Evening Post", (-363, -305, -43), [210, 174, 135]),
        (SQUARE, 42, "sq_yard", "Tram repair yard", (-1464, -488, -54), [740, 574, 202]),
        (SQUARE, 43, "sq_over", "Terez Overpass", (0, 268, 226), [4776, 580, 330]),
        (SQUARE, 49, "sq_square", "West Station Square", (0, -480, -64), [4800, 3584, 1370]),
        (STATION, 49, "ws_station", "West Station", (0, 0, -192), [8600, 8600, 1600]),
        (LUGGAGE, 41, "lg_desk", "Mail office", (-248, -355, -3), [240, 531, 152]),
        (LUGGAGE, 42, "lg_dock", "Loading bay", (24, -840, -3), [780, 400, 181]),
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
    from queue_scene import queue_scene
    queue_scene(p)
    from kin_scene import next_of_kin
    next_of_kin(p)
    from bench_scene import bench_scene
    bench_scene(p)
    from shift_scene import trains, boots
    trains(p)
    boots(p)
    from short_weight import short_weight
    short_weight(p)
    from other_rail import other_rail
    other_rail(p)
    from between_blows import between_blows
    between_blows(p)
    evening_mail(p)
    newsagent(p)
    foreman(p)
    house(p)
    dining_room(p)
    from issue_shift import issue_shift
    issue_shift(p)
    from blue_check import blue_check
    blue_check(p)
    party_line(p)
    two_knocks(p)
    inspection(p)
    relay_repair(p)
    from second_draw import second_draw
    second_draw(p)
    from seam_allowance import seam_allowance
    seam_allowance(p)
    cold_tap(p)
    mechanic(p)
    morning_run(p)
    unclaimed(p)
    returns_counter(p)
    laundress(p)
    under_counter(p)
    returns_window(p)
    winding_room(p)
    upstairs_neighbour(p)
    dispensary(p)
    districts(p)
    return p
