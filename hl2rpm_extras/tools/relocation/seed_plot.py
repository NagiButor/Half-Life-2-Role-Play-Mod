"""A find away from the truck road. No objective arrow points to the shed.

The marked fruit is the only evidence. It can be cooked without either
NPC, turned over to its owner, traded or given to Control. The patrol
takes the remaining crop on the next shift, out of sight of the player.
"""
from story import (INDUSTRIAL, LANDING, HANA, CONTROL, RESIDENTS, SOUP, is_set,
                   carrying, action, choice, en, event, fire, flag, give,
                   journal, line, reputation, rpgdata, take, trust)


SEED = "c27_seed_fruit"
STEW = "c27_baked_squash"


def available():
    return [is_set("gf_picked"), is_set("gf_spent", False), carrying(SEED)]


def settle(outcome, *extra):
    return [take(SEED), flag("gf_spent"), flag("gf_"+outcome), *extra]


def found_fruit(p):
    p.items.extend([
        rpgdata.ItemDef(id=SEED, base="generic", category="food", name=en("Notched pumpkin"),
                        desc=en("An old paper tag reads 'H. Stair C.' A nick beside the stalk. Too hard to eat raw."),
                        weight=1.7, model="models/props_outland/pumpkin01.mdl", value=2),
        rpgdata.ItemDef(id=STEW, base="generic", category="food", name=en("Baked pumpkin"),
                        desc=en("Wrapped in a scrap of newspaper. Restores 15 health."),
                        weight=.33, value=3, heal=15, stackable=True,
                        model="models/props_junk/garbage_takeoutcarton001a.mdl"),
    ])
    at = dict(where=INDUSTRIAL)
    event(p, "gf_pick", "confirm_use", flag("gf_picked"), give(SEED),
          fire("gf_clear", "Trigger"), journal("A notch by the stalk. H. Stair C."),
          target="gf_pickup", needs=[is_set("gf_picked", False)],
          prompt="Take the notched pumpkin? The tag reads 'H. Stair C.'", **at)
    event(p, "gf_taken", "map_enter", fire("gf_clear", "Trigger"),
          needs=[is_set("gf_picked")], once=False, **at)
    # Visiting the stove before the table should give a clue without
    # advancing a state or assuming that either character is alive.
    event(p, "gf_hot", "use", journal("Hot ash. There's room for one pumpkin in the oven."),
          target="gf_stove", needs=[is_set("gf_picked", False)], once=False, **at)
    event(p, "gf_empty", "use", journal("There's still a bed of hot ash. I'd need the pumpkin."),
          target="gf_stove", once=False,
          needs=[is_set("gf_picked"), is_set("gf_spent", False), carrying(SEED, False)], **at)
    event(p, "gf_roast", "confirm_use",
          *settle("cooked", action("give", item=STEW, count=2)),
          fire("gf_stove", "Kill", delay=.12),
          journal("Two hot portions. The seeds went into the fire."),
          target="gf_stove", needs=available(),
          prompt="Bake it here? You'll get two portions. The mark will be lost.", **at)
    # Retire the invisible use brush too if the pumpkin leaves this map
    # and is traded or surrendered. Leave the physical stove in place.
    event(p, "gf_ash", "map_enter", fire("gf_stove", "Kill"),
          needs=[is_set("gf_spent")], once=False, **at)
    # The report does not magically tell Hana who made it. A fresh
    # boundary after five is the first time a patrol can have visited
    # without turning the live garden off under the player's feet.
    event(p, "gf_shift", "map_enter", flag("gf_seized"),
          needs=[is_set("gf_report"), action("expired", name="gf_sweep")])
    event(p, "gf_seal", "map_enter", fire("gf_confiscate", "Trigger"),
          needs=[is_set("gf_seized")], once=False, **at)
    # Evaluate after the patrol has checked the overnight deadline.
    # Water can only be diverted at the pump. Both changes are in
    # effect by the time the player comes back through the quay door.
    for cost, _, tests in tariff():
        event(p, f"ls_price_{cost}", "map_enter",
              fire("ls_tariff", "SetPosition", f"{(cost-3)/3:.6f}"),
              where=LANDING, needs=tests, once=False)


def inform():
    return choice("I found a garden past the barrier. They're growing food.", 30, needs=available())


def control():
    return [
        line(30, "Give me the location.",
             choice("[Hand over the pumpkin] Under the power lines. Red shed by the railway.", 31,
                    needs=available(),
                    apply=settle("report", action("deadline", name="gf_sweep", value=5),
                                 reputation(CONTROL, 2), give("rpm_ration"),
                                 journal("The patrol has the address for the five o'clock sweep."))),
             choice("I must have been mistaken.", 21)),
        line(31, "Dispatch. Unregistered cultivation. East of the gas works. [short pause] Credit one ration."),
    ]


def pantry():
    return choice("[Show the pumpkin] Is that your H?", 40, needs=available())


def tariff():
    # A private promise at the window never changes the posted rate.
    for water in (False, True):
        for seized in (False, True):
            charge = (3 if water else 5) + int(seized)
            yield charge, seized, [is_set("pw_house", water), is_set("gf_seized", seized)]


def prices(buy):
    result = []
    for cost, seized, tests in tariff():
        if seized:
            result.append(buy(cost, tests))
        else:
            for deal in (False, True):
                result.append(buy(cost-int(deal), [*tests, is_set("gf_deal", deal)]))
    return result



def kitchen():
    def decide():
        return [
            choice("Nobody. Here, take it.", 41, needs=available(),
                   apply=settle("shared", trust(HANA, 15), reputation(RESIDENTS, 1), give(SOUP))),
            choice("[Barter 30] Half a day's walk. Take a token off my meals and it's yours.", 42,
                   needs=[*available(), action("skill", name="barter", op=">=", value=30)],
                   apply=settle("deal", trust(HANA, 5))),
            choice("[Strength 6] Empty your till or I take this to Civil Protection.", 43,
                   needs=[*available(), action("stat", name="str", op=">=", value=6)],
                   apply=settle("threat", action("money", value=7), trust(HANA, -40),
                                reputation(RESIDENTS, -3))),
            choice("I'll hold on to it."),
        ]
    return [
        line(40, "Under the counter. Quick. [short pause] Who else knows about the garden?",
             choice("Why this one? There are others out there.", 44), *decide()),
        line(41, "Here, eat this while it's hot. [short pause] I've got to get those seeds out before I put the pot on."),
        line(42, "One token off every bowl. [short pause] Next time, put it in a sack, for God's sake."),
        line(43, "Seven. That's all there is. [short pause] Now get out of my kitchen."),
        line(44, "See the notch by the stalk? [short pause] That's the one we keep for seed.", *decide()),
        line(45, "I told you. Get out.", greeting=[is_set("gf_threat")]),
        line(46, "They dug up the whole bed. [short pause] Even took the little ones. What are they going to do with those?",
             choice("What's left to eat?", 10), choice("I'll come back another time."),
             greeting=[is_set("gf_seized"), is_set("gf_grief", False)], apply=[flag("gf_grief")]),
    ]
