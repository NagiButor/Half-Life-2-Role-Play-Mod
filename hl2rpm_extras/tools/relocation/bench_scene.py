"""Ten minutes on the island. No forced camera, quest popup or remote voices."""
from story import (RESIDENTS, PORTERS, STATION, STUB, WARD, action, actor,
                   choice, duty, en, event, flag, give, is_set, line, place, trust)
from kin_scene import CART, TRAIN, ESZTER, HAVAS, dead, living, mark, no, pending, yes
from dlgedit.sounddata import Bark

IRMA, OTTO = "c27_irma", "c27_otto"
EARSHOT = "ws_waiting"
WEST, EAST = "ws_bench_arrival", "ws_bench_dispatch"


def work(key, title, xyz, yaw, start, hours):
    job = duty(key, title, at=xyz, yaw=yaw)
    job.start, job.duration = start, hours
    return job


def rest(marker, key, title, start, hours, needs=()):
    job = work(key, title, marker.pos, marker.angles[1], start, hours)
    job.type, job.ref = "use_marker", marker.name
    job.radius, job.markers = 18, ["sit"]
    job.conditions = list(needs)
    return job


def seats(p):
    # Each position is the foot of the seated animation, not the model
    # origin. The backrest and the clock plinth are solid. The spare place
    # on each side and the two farther benches are also usable by the player.
    def seat(i, name, x, y, height=16.7):
        return place(p, STATION, i, "marker", (x, y, .125), 180 if x < 0 else 0,
                     name=name, kind="sit", anim="rpm_sit_chair", seat_h=height, add_to_saves=True)
    west = seat(41, WEST, -49.5, 307)
    east = seat(42, EAST, 49.5, 304)
    seat(43, "ws_wait_w", -49.5, 268)
    seat(44, "ws_wait_e", 49.5, 265)
    back = seat(45, "ws_wait_back", -49.5, 766)
    seat(46, "ws_wait_post", 49.5, 740)
    wood = seat(47, "ws_wait_wood", 46, 1082, 16)
    return west, east, back, wood


def bench_scene(p):
    west, east, back, wood = seats(p)
    # The passenger coach and the platform across the tracks are outside
    # earshot. If either of the people being watched moves, stop the exchange.
    place(p, STATION, 48, "zone", (0, 305, 0), name=EARSHOT, size=[364, 322, 116])
    place(p, STATION, 50, "zone", TRAIN, name="ws_steps", size=[80, 102, 124])
    place(p, STATION, 51, "zone", CART, name="ws_trolley", size=[96, 96, 128])
    heard = action("event", name="ws_check")
    helped = [yes("warned"), yes("safe"), living(ESZTER)]

    mother = actor(p, IRMA, "Irma", RESIDENTS, "humans/group01/female_01",
        [(STATION, 19, (-122, 343, 5), 180, [])], [
            rest(west, "ir_arrive", "Wait for the relief crew", 6.4, 2.),
            rest(west, "ir_tea", "Catch the parcels run", 10., .8),
            rest(west, "ir_return", "Wait for the evening train", 16., 1.),
            work("ir_board", "Read the old departures", (-168, -192, 5), -121, 8.4, 1.6),
            rest(back, "ir_quiet", "Sit away from the gates", 18., 12.4),
            duty("ir_coach", "Count the passengers", at=(-119, 578, 5), yaw=-172),
        ], [
            line(0, "They painted over the numbers. [short pause] I can still tell you which hook was yours.",
                 choice("What did you do here?", 10),
                 choice("You know the porter?", 11,
                        needs=[heard, living(OTTO)], apply=[flag("ws_otto_id")]),
                 choice("The woman by the steps got away.", 13,
                        needs=[*helped, is_set("ws_told_irma", False)], apply=[flag("ws_told_irma")]),
                 choice("I won't keep you.")),
            line(10, "We used to have a little room under the clock. Just big enough for two coats and a kettle. I left my good coat in there."),
            line(11, "Otto's my son. We get ten minutes together if he takes the long way round with the bags."),
            line(12, "I keep saving him a place.", greeting=[dead(OTTO), heard]),
            line(13, "She got away? [short pause] Oh, good. I won't ask where."),
        ], "Go on, I'm listening.")

    son = actor(p, OTTO, "Otto", PORTERS, "humans/group02/male_04",
        [(STATION, 20, (121, 355, 5), 0, [])], [
            rest(east, "ot_round", "Break between arrivals", 7.15, .85, [living(IRMA)]),
            rest(east, "ot_tea", "Take the long way around", 10.25, 1/6, [living(IRMA)]),
            rest(east, "ot_return", "Last round", 16.33, 1/6, [living(IRMA)]),
            work("ot_cart", "Collect the baggage cart", (-119, 1070, 5), 9, 8., 2.25),
            work("ot_mail", "Meet the mail", (119, 831, 5), 7, 11., 3.),
            rest(wood, "ot_night", "Rest near the cart", 18., 12.),
            duty("ot_sort", "Check the weighbridge", at=(-79, 490, 5), yaw=-14),
        ], [
            line(0, "I'm on my break. [short pause] Please don't tell the foreman.",
                 choice("Is that your mother?", 10,
                        needs=[heard, living(IRMA)], apply=[flag("ws_irma_id")]),
                 choice("What does Havas get out of this?", 11,
                        needs=[yes("whisper"), no("away"), no("named"), no("blank"), living(HAVAS)]),
                 choice("She's at the baggage doors. I warned her.", 13,
                        needs=[*helped, is_set("ws_supper", False)],
                        apply=[flag("ws_supper"), give(STUB), trust(OTTO, 8)]),
                 choice("Keep your head down.")),
            line(10, "Irma. She worked the cloakroom here for thirty years. [short pause] They still bring her their coats."),
            line(11, "All that for a bit more on his card. [short pause] Don't tell him you heard it from me."),
            line(12, "No reason to take the long way round anymore.", greeting=[dead(IRMA), heard]),
            line(13, "You got her out. [short pause] Here. You look like you could use a hot meal."),
        ], "Can I help you?")
    for n, intro, known in ((mother, "Former attendant", "ws_irma_id"), (son, "Porter", "ws_otto_id")):
        n.actor.shared_vitals = True
        n.intro_name, n.name_flag = en(intro), known

    nearby = [action("zone", name=EARSHOT), *pending(), no("away"), no("named"), no("blank"),
              no("called"), living(WARD),
              action("npc_zone", target=IRMA, name=EARSHOT, at_marker=WEST),
              action("npc_zone", target=OTTO, name=EARSHOT, at_marker=EAST),
              action("npc_zone", target=ESZTER, name="ws_steps"),
              action("npc_zone", target=HAVAS, name="ws_trolley")]
    previous = []
    for speaker, cue, words in (
            (son, "check", "Ma. [short pause] Don't turn round. Is she still there?"),
            (mother, "window", "By the steps. [short pause] She keeps looking at that black case."),
            (son, "price", "Havas gets an extra ration for a name. [short pause] They'll take her if she claims that case.")):
        bark = Bark(cue, "custom")
        bark.text, bark.value = en(words), cue
        speaker.actor.barks.append(bark)
        event(p, "ws_"+cue, "when", action("bark", target=speaker.targetname, value="custom", cue=cue),
              where=STATION, needs=[*previous, *nearby])
        previous = [action("event", name="ws_"+cue)]
    # A rumour is enough to warn someone. It is not the clipboard,
    # a signed weigh ticket, a name given in confidence or a struck claim.
    event(p, "ws_warning", "when", mark("whisper"), mark("clerk_id"), needs=previous)
