"""Seam Allowance. Keep the duplicate finite, the shifts physical and
the brass edge usable without an essential actor or an intact receipt.
"""
import collections
import unittest
from unittest.mock import patch
from architecture import District
from seam_allowance import AGNES, MARTA, JOB, DUPLICATE, BOARD, BOX, DAY, NIGHT, CORNER
from story import BOOK, COUNTERFOIL, LANDING, LEV, PIN, RECEIPT, SQUARE
from test_standpipe import records
from test_story import CampaignCase
from dlgedit import logic
from foundry import PREFIX, files, path
import landing


class SeamAllowance(CampaignCase):
    def setUp(self):
        super().setUp()
        self.s.map = LANDING
        self.s.stats.update({"int": 4, "str": 4})
        for k in (PIN, COUNTERFOIL, DUPLICATE):
            self.s.items.pop(k, None)

    def pick(self, who, at):
        def matches(pk):
            return ((at-pk.start) % 24 < pk.duration and
                    logic.eval_conds(pk.conditions, self.s, who))
        return tuple(next(pk for pk in self.npcs[who].actor.packages if matches(pk)).point)

    def press(self, where, confirm=True):
        return [k for k,e in self.events.items()
                if e.target == "hm_"+where and e.on in ("use", "confirm_use")
                and self.fire(k, confirmed=confirm)]

    def has(self, who, node, to):
        return any(o.next == to for o in self.replies(who,node))

    def collect(self):
        self.s.stats["int"] = 6
        self.assertEqual(self.press("box"), ["hm_open"])
        self.assertTrue(self.fire("hm_begin"))
        self.assertEqual(self.s.quests[JOB], ["active",0])
        self.assertEqual(self.s.items[DUPLICATE], 1)

    def resolved(self, result):
        self.assertIn("hm_over", self.s.flags)
        self.assertEqual([k for k in ["public","forced","private","kiosk","day"]
                          if "hm_"+k in self.s.flags], [result])
        self.assertFalse(self.s.items.get(DUPLICATE))
        self.assertFalse(self.fire("hm_begin"))
        self.assertFalse(self.fire("hm_post", confirmed=True))
        self.assertFalse(self.has(MARTA,0,12))
        self.assertFalse(self.has(AGNES,0,14))
        self.assertFalse(self.has(LEV,0,40))
        self.s.map = LANDING
        self.assertEqual(self.press("box"), [])

    def test_both_dead_before_search_then_post_the_copy(self):
        self.s.dead.update([AGNES, MARTA])
        self.assertEqual(self.press("box"), ["hm_closed"])
        self.assertTrue(self.fire("hm_begin"))
        self.assertEqual(self.press("board"), ["hm_card"])
        self.assertEqual(self.press("board"), ["hm_hook"])
        self.assertEqual(self.press("box", False), [])
        self.assertEqual(self.press("box"), ["hm_open"])
        self.assertEqual(self.press("board", False), [])
        self.assertFalse(self.fire("hm_back"))
        self.assertEqual(self.press("board"), ["hm_post"])
        self.s.map = SQUARE
        self.assertFalse(self.fire("hm_back"))
        self.s.map = LANDING
        for _ in range(3):
            self.assertTrue(self.fire("hm_back"))
        self.resolved("public")

    def test_receipt_and_pin_are_exclusive_costs(self):
        self.s.items.update({COUNTERFOIL: 1, PIN: 1})
        self.assertEqual(self.press("box"), ["hm_open"])
        self.assertEqual(self.s.items[PIN], 1)
        self.assertEqual(self.s.items[COUNTERFOIL], 1)
        self.s.items.pop(COUNTERFOIL)
        self.assertEqual(self.press("box"), [])
        self.assertEqual(self.s.items[DUPLICATE], 1)

    def test_only_break_the_pin_on_confirmation(self):
        self.s.items[PIN] = 2
        self.assertEqual(self.press("box", False), [])
        self.assertEqual(self.s.items[PIN], 2)
        self.assertEqual(self.press("box"), ["hm_pick"])
        self.assertEqual(self.s.items[PIN], 1)
        self.assertEqual(self.press("box"), [])

    def test_working_shifts_cross_midnight_and_do_not_occupy_the_same_spot(self):
        for at in (0., 3., 5.49, 17.5, 23.99):
            self.assertEqual(self.pick(MARTA, at), BOX)
            self.assertEqual(self.pick(AGNES, at), DAY)
        for at in (5.5, 9., 14., 17.49):
            self.assertEqual(self.pick(MARTA, at), NIGHT)
            self.assertEqual(self.pick(AGNES, at), BOARD)
        self.s.flags.add("ld_filed")
        self.assertEqual(self.pick(MARTA, 23.), BOX)
        self.s.flags.add("ld_watch")
        self.assertEqual(self.pick(MARTA, 23.), NIGHT)
        self.assertEqual(self.pick(AGNES, 9.), DAY)
        self.collect()
        self.assertTrue(self.fire("hm_post", confirmed=True))
        self.assertEqual(self.pick(MARTA, 8.), CORNER)
        self.assertEqual(self.pick(AGNES, 8.), DAY)
        self.assertLess(self.s.vars["trust."+MARTA], 0)
        self.resolved("public")

    def test_death_after_acceptance_preserves_the_day_route(self):
        self.assertEqual(self.press("board"), ["hm_card"])
        self.assertTrue(self.fire("hm_begin"))
        self.s.dead.add(MARTA)
        self.choose(AGNES,0,15)
        self.assertEqual(self.press("box"), ["hm_open"])
        self.choose(AGNES,0,14)
        self.choose(AGNES,14,16)
        self.assertGreater(self.s.vars["trust."+AGNES], 0)
        self.resolved("day")
        # A learned operation at a different map. It must not also show
        # the Intelligence hint or consume a second page.
        self.s.map = SQUARE
        self.s.items[BOOK] = 1
        self.assertFalse(self.fire("sq_match"))
        self.assertTrue(self.fire("sq_split", confirmed=True))
        self.assertEqual(self.s.items[RECEIPT], 1)
        self.assertFalse(self.fire("sq_split", confirmed=True))

    def test_a_threat_costs_the_pin_service(self):
        self.collect()
        self.choose(MARTA,0,12)
        self.assertFalse(self.has(MARTA,12,14))
        self.s.stats["str"] = 6
        before = self.s.items.get("rpm_ration", 0)
        self.choose(MARTA,12,14)
        self.assertEqual(self.s.items["rpm_ration"], before+1)
        self.assertLess(self.s.vars["trust."+MARTA], 0)
        self.assertEqual(self.pick(MARTA, 19.), CORNER)
        self.assertFalse(self.has(MARTA,12,14))
        self.resolved("forced")

    def test_speech_or_water_then_keep_confidence(self):
        self.s.skills["speech"] = 34
        self.choose(AGNES,0,10)
        self.assertTrue(self.fire("hm_begin"))
        self.assertFalse(self.has(AGNES,10,11))
        self.s.flags.add("ld_shared")
        self.assertFalse(self.has(AGNES,10,11))
        self.s.flags.add("ld_setdown")
        self.assertTrue(self.has(AGNES,10,11))
        self.s.skills["speech"] = 35
        self.choose(AGNES,10,11)
        self.assertEqual(self.press("box"), ["hm_open"])
        self.choose(MARTA,0,12)
        self.choose(MARTA,12,13)
        self.assertIn("hm_edge", self.s.flags)
        self.assertGreater(self.s.vars["trust."+MARTA], 0)
        self.choose(MARTA,17,18)
        self.assertEqual(self.s.items[PIN], 2)
        self.assertFalse(self.has(MARTA,17,18))
        self.resolved("private")

    def test_private_warning_is_delivered_in_person(self):
        self.collect()
        self.s.map = SQUARE
        self.choose(LEV,0,40)
        self.choose(LEV,40,-1)
        self.assertNotIn("hm_over", self.s.flags)
        self.assertNotIn("sq_cot", self.s.flags)
        self.choose(LEV,0,40)
        self.choose(LEV,40,41)
        self.assertIn("sq_cot", self.s.flags)
        self.assertGreater(self.s.vars["trust."+LEV], 0)
        self.assertFalse(self.fire("hm_back"))
        self.resolved("kiosk")

    def test_standing_points_leave_a_clear_lane_and_use_trace(self):
        # Player and citizen hulls need 32 HU between their centres.
        # Keep a full walk lane in front with room for steering.
        for (x,y,_), target, half in ((BOARD,-242,22), (BOX,581,10)):
            self.assertGreaterEqual(-748 - (y+16), 42)
            self.assertGreaterEqual(abs(target-x), half+20)
            self.assertGreaterEqual(y-16, -843)

    def test_shift_change_under_the_fanlight(self):
        # The graph can link across a low strip even when an NPC trying
        # to step onto it hits the transom. Test both approaches with a
        # standing human hull and no step, then check the matching nodes.
        m = District()
        landing.routes(m)
        nodes = [tuple(map(float, o["origin"].split())) for o in records(m)
                 if o.get("classname") == "info_node"]
        with patch.object(m, "brush", wraps=m.brush) as solids:
            landing.fanlight(m)
        self.assertTrue(solids.called)
        for x in (-38, 14):
            self.assertTrue(any(nx == x and -82 <= y < -40 and z == 166 for nx,y,z in nodes))
            self.assertTrue(any(nx == x and 16 < y <= 64 and z == 166 for nx,y,z in nodes))
            for call in solids.call_args_list:
                (a,b,c),(d,e,f) = call.args[:2]
                self.assertTrue(d <= x-16 or a >= x+16 or e <= -40 or b >= 16 or
                                f <= 160 or c >= 232, (x, call.args[:2]))

    def test_night_collection_is_lit_from_the_wall(self):
        m = District()
        landing.returns(m)
        props = list(records(m))
        def pos(o):
            return tuple(map(float, o["origin"].split()))
        for key in ("board", "box"):
            target, = [o for o in props if o.get("targetname") == "hm_"+key]
            x,y,z = pos(target)
            lamp, = [o for o in props if o["classname"] == "light" and pos(o)[0] == x]
            cover, = [o for o in props if o.get("model", "").endswith("light_cagelight02_on.mdl")
                      and pos(o)[0] == x]
            self.assertLess(pos(cover)[1], y)
            self.assertGreater(pos(lamp)[1], y)
            self.assertLess(z, pos(lamp)[2])
            self.assertLess(pos(lamp)[2], pos(cover)[2])
            self.assertEqual(cover["solid"], "0")

    def test_physical_hardware_and_shared_paper(self):
        scene = landing.landing_c()
        props = list(records(scene))
        groups = collections.defaultdict(list)
        for obj in props:
            groups[obj.get("targetname")].append(obj)
        for name in ("hm_board", "hm_box"):
            button, = groups[name]
            self.assertEqual(button["classname"], "func_button")
            self.assertEqual(button["spawnflags"], "1025")
        sheet, = groups["hm_copy"]
        self.assertEqual(sheet["model"], path("gantry_copy"))
        self.assertEqual(sheet["StartDisabled"], "1")
        self.assertEqual(sheet["solid"], "0")
        for key in ("gantry_hooks", "gantry_letters", "gantry_copy"):
            self.assertIn(path(key), scene.props)
        for key in ("gantry_hooks", "gantry_copy"):
            for tail in (".vmt", ".vtf"):
                self.assertIn("materials/"+PREFIX+"menders"+tail, set(files([key])))
        self.assertNotIn("materials/"+PREFIX+"menders.vtf", set(files(["gantry_door"])))


if __name__ == "__main__":
    unittest.main()
