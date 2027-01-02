"""The public shift register. The pole camera and the roster share one permission."""
from dlgedit.termdata import TerminalDef, TermEntry
from forecourt import WALK
from labour_exchange import screen, SWITCH
from story import (BELA, BOOK, CONTROL, PASS, PORTERS, RECEIPT, RESIDENTS,
                   SQUARE, STUB, action, carrying, en, event, flag, give,
                   is_set, journal, place, reputation, take)

REGISTER = "c27_short_crew"
DESK = "sq_labour_panel"


def exchange_register(p, offer, permit):
    d = TerminalDef(REGISTER)
    d.style = "combine"
    d.title = en("WEST  /  ASSIGNMENTS")
    d.header = en("Market post  /  Public window")
    p.terminals.append(d)
    place(p, SQUARE, 62, "terminal", screen(WALK), 90, name=DESK,
          terminal=REGISTER, model=SWITCH, add_to_saves=True)

    def entry(key, label, *, document="", needs=(), actions=(), result=""):
        r = TermEntry(key)
        r.title = en(label)
        r.text = en(document) if document else {}
        r.conditions = list(needs)
        r.actions = list(actions)
        r.once = bool(actions)
        r.result = en(result) if result else {}
        d.entries.append(r)

    def standing(op, n):
        return action("rep", faction=CONTROL, op=op, value=n)

    # A rail worker may sign off his own assignment. He loses the
    # original chit before the other man can come through the barrier.
    entry("1", "Unfilled shifts", document=(
        "PARCELS   /   evening collection\n\nCart 3 short one hand. "
        "Present your chit here to assign a substitute from the Market work detail. "
        "The post will release one worker. Your own copy will be retained.\n\n"
        "Do not approach the camera during transfer."),
          needs=[is_set("sq_paid", False), is_set("sq_filed", False), is_set("tr_decided", False)])
    entry("2", "Use my mail chit for the fitter", needs=[
        *offer, is_set("tr_broken", False), is_set("sq_paid", False), carrying(PASS),
        is_set("sq_filed", False), standing(">", -10)],
          actions=[take(PASS), flag("tr_reassigned"), *permit()],
          result="Chit retained. One return to West authorised.")
    entry("3", "Cart 3  /  transfer", document=(
        "SUBSTITUTION RECORDED\n\nOne worker released from the Market detail. "
        "The original chit has been cancelled. The next shift is subject to local approval."),
          needs=[is_set("tr_reassigned")])
    entry("4", "Identification pending", document=(
        "IMAGE HELD\n\nA face was captured on the restricted track at Market. "
        "Remain available for questioning. Do not use another citizen's number."),
          needs=[is_set("tr_picture")])
    entry("5", "Additional issue", document=(
        "ONE SUPPLEMENTARY PORTION\n\nA verified report of a duplicate work number "
        "or an unregistered occupant qualifies the bearer for one blue meal stub. "
        "Collect at this window. Present the stub at the canteen on Canal Nine."),
          needs=[is_set("tr_benefit", False)])
    # A single entitlement across all neighbourhoods. Two reports,
    # or reloading a previous cell after collecting, never buy two meals.
    entry("6", "Collect blue meal stub", needs=[
        is_set("tr_benefit", False), standing(">=", 1), {**is_set("tr_held"), "or": True},
        {**is_set("ls_confirm"),"or":True}, is_set("bc_filed")], actions=[flag("tr_benefit"), give(STUB)],
          result="Issued. Collect your portion at Stair C.")
    entry("7", "Supplement issued", document=(
        "COLLECTED   /   West\n\nFurther reports will be filed without a second allowance."),
          needs=[is_set("tr_benefit")])
    entry("8", "Work permit suspended", document=(
        "REPORT TO YOUR UNIT\n\nYour work permit cannot be transferred."),
          needs=[standing("<=", -10)])

    # The crew can still get its rations after the foreman's death.
    # Never turn a failed personal job into a success, grant a ride,
    # or put words about a meeting with Bela in Lev's mouth.
    missing = [action("alive", target=BELA, **{"not": True}), is_set("sq_found"),
               is_set("sq_paid", False), is_set("sq_filed", False)]
    event(p, "sq_fallback", "when",
          journal("Bela is dead. The crew still needs the stamp. Try the public window across the tracks from the stop."),
          where=SQUARE, needs=missing)
    entry("9", "Cart 3  /  no foreman", needs=missing, document=(
        "PARCELS    /    CONTINGENCY\n\nThe pump house stamp releases rations to the crew. "
        "Without the foreman's countersignature the bearer cannot be paid.\n\n"
        "Any names on the reverse are forwarded to Civil Protection. Separate private "
        "correspondence at the newspaper stand before filing."))
    entry("10", "File receipt only", needs=[*missing, carrying(RECEIPT), is_set("sq_torn")],
          actions=[take(RECEIPT), flag("sq_filed"), reputation(PORTERS, 1),
                   journal("The crew will eat. I kept the addresses out of the file.")],
          result="Crew rations released. No additional names.")
    entry("11", "File book and report names", needs=[*missing, carrying(BOOK), is_set("sq_torn", False)],
          actions=[take(BOOK), flag("sq_filed"), flag("sq_listed"), reputation(PORTERS, 1),
                   reputation(CONTROL, 2), reputation(RESIDENTS, -4),
                   journal("The crew will eat. Civil Protection has the addresses on the back.")],
          result="Crew rations released. Addresses forwarded.")
    entry("12", "Cart 3  /  received", needs=[is_set("sq_filed")], document=(
        "PUMP HOUSE   /   FOUR SACKS\n\nSignature verified. Rations released to the regular crew. "
        "Bearer allowance withheld."))
    from blue_check import register
    register(entry)
