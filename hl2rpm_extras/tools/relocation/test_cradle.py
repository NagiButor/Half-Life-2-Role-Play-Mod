"""Mechanical and narrative invariants of the three public telephone sets."""
from itertools import product
from math import dist
import re
import unittest

from architecture import District
from facades import Elevation
from forecourt import WALK
from dlgedit import logic
import cradle
import hall
import luggage
import story
from test_story import CampaignCase
import wire_court as court


def xyz(row):
    return tuple(map(float, row["origin"].split()))


class Instruments(unittest.TestCase):
    def assemblies(self):
        def square(m):
            court.booths(Elevation(m, (*court.LOT, WALK), "south"))
        for build, name, button, face in (
            (hall.waiting, "ws_receiver", "ws_payphone", 1),
            (luggage.parcels_line, "lg_handset", "lg_phone", 1),
            (square, "sq_hook", court.PHONE, -1),
        ):
            m = District()
            build(m)
            items = [dict(re.findall(r'"([^"]+)" "([^"]*)"', row)) for row in m.entities]
            yield name, button, face, items, {e["targetname"]:e for e in items if e.get("targetname")}, m

    def test_map_owns_only_the_transient_assembly(self):
        for name, button, face, items, indexed, m in self.assemblies():
            tagged = {e.get("targetname") for e in items
                      if cradle.MOTION in e.get("ResponseContext", "").split(",")}
            self.assertEqual(tagged, {name, button, name+"_plug", name+"_lead", name+"_lift"})
            pivot, receiver = indexed[name+"_lift"], indexed[name]
            self.assertEqual(receiver["parentname"], pivot["targetname"])
            self.assertEqual((receiver["solid"], receiver["DisableBoneFollowers"]), ("0", "1"))
            self.assertEqual(indexed[button]["spawnflags"], "1025")
            self.assertIn("rpm_control:Telephone", indexed[button]["ResponseContext"])
            self.assertEqual(pivot["wait"], "-1")
            self.assertEqual(bool(int(pivot["spawnflags"]) & 2), face < 0)
            self.assertGreater(cradle.DEAD, 2*float(pivot["distance"])/float(pivot["speed"]))
            outputs = next(row for row in m.entities if f'"targetname" "{name}_lift"' in row)
            for pin, command in (("OnOpen", "spawnflags 1"), ("OnFullyClosed", "spawnflags 1025"),
                                 ("OnOpen", name+"_click"), ("OnFullyClosed", name+"_rest")):
                self.assertTrue(any(pin in s and command in s for s in outputs.splitlines()), (name, pin, command))

    def test_cord_ends_follow_the_mirrored_cabinet_and_the_moving_plug(self):
        for name, _, face, _, indexed, _ in self.assemblies():
            x,y,z = xyz(indexed[name])
            fixed, plug = indexed[name+"_lead"], indexed[name+"_plug"]
            self.assertNotIn("parentname", fixed)
            self.assertEqual(fixed["NextKey"], plug["targetname"])
            self.assertEqual(plug["parentname"], name+"_lift")
            for entity, expected in ((fixed, (x+face*5.6, y+face*11.1, z-1)),
                                     (plug, (x-face*.85, y+face*8.7, z+9.3))):
                self.assertLess(dist(xyz(entity), expected), .35)
            # Source subtracts 100 from Slack. The lead must also reach
            # the moving tip and leave a loop below the coin tray.
            free = int(dist(xyz(fixed), xyz(plug)))+int(fixed["Slack"])-100
            self.assertGreater(free, 32)
            self.assertLess(free, 50)


class Line(CampaignCase):
    def test_one_physical_action_per_press_including_silent_and_confirmed_calls(self):
        # Simulate pre-event conditions. Guard order separately: an answer
        # sets lg_answered, so idle branches must come before the answer.
        flags = ("ws_through", "lg_rang", "ls_signal", "sq_listed", "ls_resolved", "ls_lost",
                 "lg_answered", "sq_alarm", "sq_wire_alarm", "ls_clear", "ls_confirm", "sq_patched")
        for target in ("lg_phone", court.PHONE):
            motions = [e for e in self.p.events if e.target == target and
                       any(a.get("input") == "Open" for a in e.actions)]
            self.assertEqual(len(motions), 2 if target == "lg_phone" else 5)
            for e in motions:
                opens = [a["target"] for a in e.actions if a.get("input") == "Open"]
                closes = [a for a in e.actions if a.get("input") == "Close"]
                self.assertEqual(opens, [a["target"] for a in closes])
                self.assertEqual(len(opens), 1)
                delay = {"sq_call_malin": cradle.WARNING, "sq_test_receive": cradle.CALL,
                         "lg_receive": cradle.CALL}.get(e.id, cradle.DEAD)
                self.assertEqual(closes[0]["delay"], delay)
            for values in product((False, True), repeat=len(flags)):
                self.s.flags = {k for k, v in zip(flags, values) if v}
                actual = [e.id for e in motions if logic.eval_conds(e.conditions, self.s)]
                self.assertEqual(len(actual), 1, (target, self.s.flags, actual))
            ids = [e.id for e in motions]
            self.assertLess(ids.index("lg_quiet" if target == "lg_phone" else "sq_no_caller"),
                            ids.index("lg_receive" if target == "lg_phone" else "sq_test_receive"))

    def test_hooks_and_switch_match_the_persistent_outcome_after_reload(self):
        for key, name, button in (("sq_test_hook", "sq_hook", court.PHONE), ("lg_hook", "lg_handset", "lg_phone")):
            e = self.events[key]
            self.assertFalse(e.once)
            self.assertEqual(e.on, "map_enter")
            self.assertIn(story.fire(name+"_lift", "Close"), e.actions)
            self.assertIn(story.fire(button, "AddOutput", "spawnflags 1025"), e.actions)
            self.assertFalse(any(a.get("input") == "PlaySound" for a in e.actions))
        for key in ("sq_test_hook", "sq_patch"):
            self.assertIn(story.fire(court.JACK, "AddOutput", "spawnflags 1"), self.events[key].actions)
        warning = self.events["sq_call_malin"]
        self.assertEqual(warning.on, "confirm_use")
        taps = [a["delay"] for a in warning.actions if a.get("target") == "sq_hook_tap"]
        self.assertEqual(len(taps), 2)
        self.assertTrue(0 < taps[0] < taps[1] < cradle.WARNING)
