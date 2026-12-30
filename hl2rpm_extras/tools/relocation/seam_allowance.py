"""Stair C. Seam Allowance, the other half of the alterations receipt.

The sewing board and the returns box are usable even in an empty yard.
They have different functions. One is public, one is where the clerk
leaves the duplicate for collection. Neither spawns an invisible tenant.
"""
from story import (COUNTERFOIL, LANDING, LEV, PIN, RESIDENTS, action, actor, carrying,
                   choice, duty, en, event, fire, flag, give, is_set, journal, line,
                   model, reputation, rpgdata, take, task, trust)
from second_draw import alive, dead

AGNES = "c27_agnes"
MARTA = "c27_marta"
JOB = "c27_seam"
DUPLICATE = "c27_tailor"
# Stand to one side of each use target. The north rail occupies the
# lane to y=-748. Two hulls can pass without scraping it, and the
# worker does not intercept Use from in front of either paper.
BOARD = (-286, -813, 164)
BOX = (617, -811, 164)
DAY = (-496, 114, 164)
NIGHT = (-334, 118, 164)
CORNER = (1067, -357, 164)


def yes(key):
    return is_set("hm_"+key)


def no(key):
    return is_set("hm_"+key, False)


def mark(key):
    return flag("hm_"+key)


def pending():
    return [no("over"), carrying(DUPLICATE)]


def settle(outcome):
    return [take(DUPLICATE), mark(outcome), mark("over")]


def shifts(who):
    day = who == AGNES
    home, yaw = (DAY, 110) if day else (NIGHT, 59)
    prefix = "hm_am_" if day else "hm_pm_"
    work = duty(prefix+"work", "Collect the work cards" if day else "Check the returns box",
                at=BOARD if day else BOX, yaw=-30 if day else -145)
    work.start, work.duration = (5.5 if day else 17.5), 12.
    before = []
    if not day:
        for key in ("public", "forced"):
            before.append(duty(prefix+key, "Keep away from the menders' table",
                               at=CORNER, yaw=177, needs=[yes(key)]))
    # The crossing has to be occupied. Just learning that a statement
    # was taken elsewhere cannot clear the gallery.
    return [*before,
            duty(prefix+"inside", "Wait out the inspection", at=home, yaw=yaw,
                 needs=[is_set("ld_watch")]),
            work, duty(prefix+"wash", "Take the linen in", at=home, yaw=yaw)]


def papers(p):
    p.items.append(rpgdata.ItemDef(
        id=DUPLICATE, base="note", category="note", name=en("No. 114. Collector's copy"),
        desc=en("A thin grey duplicate, cut to the width of a letter slot."),
        text=en("MARKET POST     114     C / NIGHT\n\n"
                "Two coats. Pocket openings closed as instructed.\n"
                "Additional issue     1 food parcel\n"
                "Basis     Confirmation of occupancy, upper flat\n"
                "Received     M.\n\n"
                "In pencil, underneath the stamp\n"
                "I was told they'd only move her downstairs."),
        model="models/props_c17/paper01.mdl", weight=0., value=0, quest=True))
    job = model.Quest(JOB)
    job.title = en("Seam Allowance")
    job.desc = en("The women in the drying room share one coat. Someone at Market post "
                  "issued them an extra parcel for a name.")
    step = model.Stage()
    step.title = en("The night collection")
    step.desc = en("The shears mark the day board. The blue returns box is at the other green door. "
                   "Marta works nights. Lev keeps private mail on the station square.")
    step.objectives = [
        task("find", "Check the return for order 114 at the blue box.", "cond", "hm_box",
             checks=[yes("got")]),
        task("choose", "Take the copy to Marta or Lev, or pin it up by the shears.",
             "cond", "hm_board", checks=[yes("over")]),
    ]
    step.final = True
    job.stages, job.xp = [step], 20
    p.quests.append(job)
    event(p, "hm_begin", "when", action("quest_start", quest=JOB), needs=[yes("ask")])

    event(p, "hm_hours", "use",
          journal("Day shift starts at half past five. The returns box is by the other green door."),
          where=LANDING, target="hm_board", needs=[yes("card"), no("got"), alive(AGNES)], once=False)
    event(p, "hm_hook", "use", mark("told"),
          journal("Under the clip, a sketch of two thumbs pressing the ends of a letter slot."),
          where=LANDING, target="hm_board", needs=[yes("card"), no("got"), dead(AGNES), no("told")])
    event(p, "hm_card", "use", mark("card"), mark("ask"),
          journal("Day, Agnes. Night, Marta. 114. Extra parcel for an address. Duplicate in the blue box."),
          where=LANDING, target="hm_board", needs=[no("got"), no("over")])
    # Jobs on either end of the yard can be found first. A pin reaches
    # the catch but breaks. The receipt shows how to flex the card slot.
    # Keep these predicates complementary so a press can't spend a pin
    # and try a second confirmation via a different path.
    box = dict(where=LANDING, target="hm_box")
    blind = [no("told"), carrying(COUNTERFOIL, False),
             action("stat", name="int", op="<", value=6)]
    event(p, "hm_closed", "use", mark("ask"),
          journal("The slot catches. Try a hairpin or the alterations receipt, or ask by the shears."),
          needs=[no("got"), *blind, carrying(PIN, False)], once=False, **box)
    for key, access, cost, question in (
        ("pick", [*blind, carrying(PIN)], [take(PIN)],
         "Break a hairpin under the catch and take the collector's copy?"),
        ("open", [{**yes("told"), "or": True}, {**carrying(COUNTERFOIL), "or": True},
                  action("stat", name="int", op=">=", value=6)], [],
         "Press both ends of the slot and take the collector's copy?")
    ):
        event(p, "hm_"+key, "confirm_use", *cost, give(DUPLICATE), mark("got"), mark("ask"),
              journal("A parcel for confirming who lived upstairs. Signed M."),
              prompt=question, needs=[no("got"), *access], **box)
    event(p, "hm_board_done", "use", journal("Nobody has taken it down."),
          where=LANDING, target="hm_board", needs=[yes("public")], once=False)
    event(p, "hm_post", "confirm_use", *settle("public"), fire("hm_copy", "Enable"),
          trust(MARTA, -24), reputation(RESIDENTS, 1),
          journal("The copy is up on the board. Anyone coming off shift can read it."),
          where=LANDING, target="hm_board", needs=pending(),
          prompt="Pin the signed copy to the day board for the whole building to read?")
    event(p, "hm_back", "map_enter", fire("hm_copy", "Enable"),
          where=LANDING, once=False, needs=[yes("public")])


def menders(p):
    def order():
        return choice("Who put a name on order one fourteen?", 10,
                      needs=[no("got")], apply=[mark("ask")])

    def copy():
        return choice("[Show collector's copy] You were paid to identify her.", 12,
                      needs=pending())

    def agnes():
        return choice("Did you hear about Agnes?", 21, needs=[dead(AGNES), no("heard")],
                      apply=[mark("heard")])

    def deal():
        return choice("[Tear it up] Show me how to keep a name off the next one.", 13,
                      needs=pending(), apply=[*settle("private"), mark("edge"), trust(MARTA, 20)])

    actor(p, AGNES, "Agnes", RESIDENTS, "humans/group01/female_03",
          [(LANDING, 17, DAY, 110, [])], shifts(AGNES), [
              line(0, "Hold that up to the light. [short pause] See those little holes? That's where the old number was.",
                   choice("You're changing the numbers?", 1),
                   choice("[Alterations receipt] Is this your handwriting?", 2,
                          needs=[carrying(COUNTERFOIL), no("over")],
                          apply=[mark("ask"), mark("told")]),
                   order(),
                   choice("[Show the copy] There's a payment on the back.", 14, needs=pending()),
                   choice("What happened to your partner?", 15, needs=[dead(MARTA), no("got")],
                          apply=[mark("told"), mark("ask")]),
                   choice("I'll leave you to it.")),
              line(1, "A train comes in. We cut the tabs off, empty the pockets and sew them shut.",
                   order(), choice("Good luck.")),
              line(2, "I wrote that. Marta was supposed to send the stamp back. She sent the whole page. "
                      "[short pause] Squeeze the ends of the slot, you'll see."),
              line(10, "You want the name on the night shift, by the shears.",
                   choice("[Speech 35] I can check the duplicate without taking this to the post.", 11,
                          needs=[action("skill", name="speech", op=">=", value=35)], apply=[mark("told")]),
                   choice("I brought the water. You can trust me.", 11,
                          needs=[is_set("ld_setdown"), action("skill", name="speech", op="<", value=35)],
                          apply=[mark("told")]),
                   choice("I'll look into it.")),
              line(11, "Other green door. Put your thumbs at either end of the slot and press together."),
              line(14, "A parcel? [short pause] She said the canteen let her take the ends home.",
                   choice("I'll leave this with you.", 16, needs=pending(),
                          apply=[*settle("day"), trust(AGNES, 17), mark("edge")]),
                   choice("Let me decide what to do with it.")),
              line(15, "We used to leave notes under the clip. [short pause] That's how she showed me the catch."),
              line(16, "I'll keep it out of the post. Do the same for me. "
                       "Fold your receipt on the brass edge of the boxes at the kiosk. Leave the names inside."),
              line(17, "I keep looking up when I hear somebody coming along the boards.",
                   greeting=[dead(MARTA), yes("over")]),
              line(18, "I've had three people come up here and ask me to read it to them.",
                   greeting=[yes("public"), alive(MARTA)]),
              line(19, "There hasn't been any bread to take home since you came.", greeting=[yes("forced"), alive(MARTA)]),
              line(20, "I have it somewhere safe.", greeting=[yes("day"), alive(MARTA)]),
          ], "Mind the points.")

    actor(p, MARTA, "Marta", RESIDENTS, "humans/group01/female_06",
          [(LANDING, 18, NIGHT, 59, [])], shifts(MARTA), [
              line(0, "Oh, I know what you're going to ask. [short pause] No, he doesn't get his own coat back.",
                   choice("What do you get?", 1), order(), copy(), agnes(),
                   choice("Sorry, I thought you were someone else.")),
              line(1, "One coat between us. There's a comb in the lining. Whoever finds it gets to use it first.",
                   order(), copy(), choice("I'll let you work.")),
              line(10, "They asked if she still lived there. I said yes. [short pause] Would you have said no?",
                   choice("[The crossing] I told them where you slept.", 11,
                          needs=[is_set("ld_filed"), no("told")], apply=[mark("told"), trust(MARTA, -6)]),
                   choice("Agnes can't tell me. She's dead.", 11, needs=[dead(AGNES), is_set("ld_filed", False)],
                          apply=[mark("told")]),
                   choice("I can use the brass edge at the kiosk.", 11,
                          needs=[is_set("sq_self_cut"), alive(AGNES), is_set("ld_filed", False)],
                          apply=[mark("told")]),
                   choice("Depends who was asking.")),
              line(11, "It's by the other green door. Squeeze both ends of the slot. Go on, have a look."),
              line(12, "Two days we had nothing. I told them what they wanted. "
                       "[short pause] And when they came up the stairs I didn't make a sound.",
                   deal(),
                   choice("[Strength 6] Give me the parcel or everyone finds out.", 14,
                          needs=[*pending(), action("stat", name="str", op=">=", value=6)],
                          apply=[*settle("forced"), give("rpm_ration"), trust(MARTA, -23),
                                 reputation(RESIDENTS, -2)]),
                   choice("I'm keeping this for now.")),
              line(13, "The kiosk has brass boxes. Fold the page over the edge. "
                       "Hide the names in the one without a number. [short pause] Just send back the stamp."),
              line(14, "Here. [short pause] Try not to drop any."),
              line(15, "It's still there. People cross to the other side when they see me coming.",
                   greeting=[yes("public")]),
              line(16, "You've had your share.", greeting=[yes("forced")]),
              line(17, "Keep the pins. We save the straight ones.",
                   choice("[Take two pins] I can use those.", 18, needs=[no("pins")],
                          apply=[give(PIN, 2), mark("pins")]), agnes(), choice("Another time."),
                   greeting=[yes("private"), no("pins")]),
              line(18, "Bend them too far and they'll snap."),
              line(19, "Did it work? With the boxes, I mean.", agnes(), choice("I'll tell you later."),
                   greeting=[yes("private"), yes("pins")]),
              line(20, "She hasn't asked me where the food came from. [short pause] She used to ask every night.",
                   greeting=[yes("day"), alive(AGNES)]),
              line(21, "I heard. [short pause] I still leave the comb in the lining."),
              line(22, "They stopped putting the extra one in.", greeting=[yes("kiosk")]),
              line(23, "I wish I'd told her myself.", greeting=[yes("day"), dead(AGNES)]),
          ], "What is it?")


def kiosk_option():
    return choice("[Collector's copy] Someone's trading addresses for food. Can you warn them?", 40,
                  needs=pending())


def kiosk_warning():
    return line(40, "Give it here. I'll get word to the people on the list before the next collection.",
                choice("[Leave the copy] Keep her name out of it.", 41, needs=pending(),
                       apply=[*settle("kiosk"), trust(LEV, 12), reputation(RESIDENTS, 2), flag("sq_cot")]),
                choice("I haven't decided."))


def seam_allowance(p):
    papers(p)
    menders(p)
