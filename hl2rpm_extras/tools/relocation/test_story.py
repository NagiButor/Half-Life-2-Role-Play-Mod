"""Exercise authored choices using the same data that drives the CK preview."""
from collections import Counter
from pathlib import Path
import json
import tempfile
import unittest

import numpy as np

import rail_sock
import story as west
import other_rail as rail
from cast import BEATS, CAST, LANG, PA, TAKES, take_id, voiced_lines
from seam_allowance import AGNES, MARTA
from dlgedit import audio, logic, model, validate


class CampaignCase(unittest.TestCase):
    def setUp(self):
        self.folder = tempfile.TemporaryDirectory()
        self.addCleanup(self.folder.cleanup)
        self.p = west.make_project(Path(self.folder.name))
        self.s = logic.SimState()
        self.s.map = west.STATION
        self.npcs = {n.targetname: n for n in self.p.npcs}
        self.events = {e.id: e for e in self.p.events}
        self.assertTrue(self.fire("ws_arrival"))

    def fire(self, name, confirmed=False):
        e = self.events[name]
        if e.on == "confirm_use" and not confirmed:
            return False
        if e.once and name in self.s.events or e.map and e.map != self.s.map:
            return False
        if not logic.eval_conds(e.conditions, self.s):
            return False
        self.s.events.add(name)
        logic.run_actions(e.actions, self.s, self.p)
        return True

    def replies(self, who, node):
        return [o for o in self.npcs[who].node(node).options if logic.eval_conds(o.conditions, self.s, who)]

    def choose(self, who, node, to):
        found = [o for o in self.replies(who, node) if o.next == to]
        self.assertEqual(len(found), 1, (who, node, to))
        opt = found[0]
        ok, _ = logic.check_passes(opt.check, self.s)
        target = opt.next if ok else opt.fail_next
        logic.run_actions(opt.actions if ok else opt.fail_actions, self.s, self.p, who)
        if target >= 0:
            logic.run_actions(self.npcs[who].node(target).actions, self.s, self.p, who)
        return target

    def talk(self, who):
        logic.run_actions(self.npcs[who].node(0).actions, self.s, self.p, who)


class Transfer(CampaignCase):
    def pick_seed(self):
        from seed_plot import SEED
        self.s.map = west.INDUSTRIAL
        self.assertTrue(self.fire("gf_hot"))
        self.assertFalse(self.fire("gf_pick"))
        self.assertTrue(self.fire("gf_pick", True))
        self.assertFalse(self.fire("gf_pick", True))
        self.assertTrue(self.fire("gf_taken"))
        self.assertTrue(self.fire("gf_taken"))
        self.assertEqual(self.s.items[SEED], 1)

    def buy_bowl(self, cost):
        self.s.map = west.LANDING
        self.s.items["rpm_credits"] = cost-1
        self.assertNotIn(14, [o.next for o in self.replies(west.HANA, 10)])
        self.s.items["rpm_credits"] = cost
        self.choose(west.HANA, 10, 14)
        self.assertEqual(self.s.items["rpm_credits"], 0)

    def test_canteen_strip_tracks_public_tariff_and_private_discount(self):
        self.s.map = west.LANDING
        for water, swept, deal, posted, charged in (
                (0, 0, 0, 5, 5), (0, 0, 1, 5, 4), (1, 0, 1, 3, 2),
                (1, 0, 0, 3, 3), (0, 1, 0, 6, 6), (1, 1, 0, 4, 4)):
            for key, active in (("pw_house", water), ("gf_seized", swept), ("gf_deal", deal)):
                (self.s.flags.add if active else self.s.flags.discard)(key)
            for revisit in range(2):
                rates = [e for tag, e in self.events.items() if tag.startswith("ls_price_")
                         and self.fire(tag)]
                self.assertEqual(len(rates), 1)
                self.assertEqual(rates[0].on, "map_enter")
                self.assertEqual(rates[0].actions, [
                    west.fire("ls_tariff", "SetPosition", f"{(posted-3)/3:.6f}")])
            self.buy_bowl(charged)

    def test_seed_without_a_cook_or_a_guard(self):
        from seed_plot import SEED, STEW
        self.s.dead.update((west.HANA, west.WARD))
        self.pick_seed()
        self.assertFalse(self.fire("gf_hot"))
        self.assertFalse(self.fire("gf_ash"))
        self.assertFalse(self.fire("gf_empty"))
        self.s.items[SEED] = 0
        self.assertTrue(self.fire("gf_empty"))
        self.s.items[SEED] = 1
        self.assertFalse(self.fire("gf_roast"))
        self.assertTrue(self.fire("gf_roast", True))
        self.assertTrue(self.fire("gf_taken"))
        self.assertFalse(self.fire("gf_roast", True))
        self.assertTrue(self.fire("gf_ash"))
        self.assertTrue(self.fire("gf_ash"))
        self.assertFalse(self.fire("gf_empty"))
        self.assertEqual(self.s.items[STEW], 2)
        self.assertEqual(self.s.items[SEED], 0)
        self.assertFalse(self.fire("gf_shift"))

    def test_seed_barter_does_not_cancel_repair_discount(self):
        self.pick_seed()
        self.s.map = west.LANDING
        self.choose(west.HANA, 0, 40)
        self.s.skills["barter"] = 29
        self.assertNotIn(42, [o.next for o in self.replies(west.HANA, 40)])
        self.s.skills["barter"] = 30
        self.choose(west.HANA, 40, 44)
        self.choose(west.HANA, 44, 42)
        self.assertNotIn(40, [o.next for o in self.replies(west.HANA, 0)])
        self.assertNotIn(30, [o.next for o in self.replies(west.WARD, 14)])
        self.buy_bowl(4)
        self.s.flags.add("pw_house")
        self.buy_bowl(2)

    def test_seed_threat_loses_canteen_and_does_not_pay_twice(self):
        self.pick_seed()
        self.s.map = west.LANDING
        self.s.stats["str"] = 5
        self.assertNotIn(43, [o.next for o in self.replies(west.HANA, 44)])
        self.s.stats["str"] = 6
        self.s.items["rpm_credits"] = 0
        self.choose(west.HANA, 40, 43)
        self.assertEqual(self.s.items["rpm_credits"], 7)
        self.assertEqual(self.s.vars["trust."+west.HANA], -40)
        self.assertEqual(self.s.faction_rep[west.RESIDENTS], -3)
        self.assertEqual([n.id for n in self.npcs[west.HANA].nodes
                          if n.greeting and logic.eval_conds(n.greeting, self.s)], [45])
        self.assertEqual(self.replies(west.HANA, 45), [])
        self.assertNotIn(43, [o.next for o in self.replies(west.HANA, 44)])

    def test_duplicate_seed_cannot_collect_another_reward(self):
        from seed_plot import SEED
        self.pick_seed()
        self.s.map = west.LANDING
        self.choose(west.HANA, 0, 40)
        self.choose(west.HANA, 40, 41)
        self.assertEqual(self.s.vars["trust."+west.HANA], 15)
        self.assertEqual(self.s.items[west.SOUP], 1)
        self.s.items[SEED] = 1
        self.s.map = west.INDUSTRIAL
        self.assertFalse(self.fire("gf_roast", True))
        self.assertTrue(self.fire("gf_ash"))
        self.assertNotIn(30, [o.next for o in self.replies(west.WARD, 0)])

    def test_seed_report_waits_for_shift_after_midnight(self):
        self.pick_seed()
        self.s.map = west.STATION
        self.s.day, self.s.hour = 3, 21.
        self.choose(west.WARD, 14, 30)
        self.choose(west.WARD, 30, 21)
        self.assertNotIn("gf_report", self.s.flags)
        self.choose(west.WARD, 0, 30)
        self.choose(west.WARD, 30, 31)
        self.assertEqual(self.s.faction_rep[west.CONTROL], 2)
        self.assertNotIn("trust."+west.HANA, self.s.vars)
        self.assertEqual(self.s.items["rpm_ration"], 1)
        self.s.dead.add(west.WARD)
        self.s.day, self.s.hour = 4, 4.99
        self.s.map = west.INDUSTRIAL
        self.assertFalse(self.fire("gf_shift"))
        self.assertFalse(self.fire("gf_seal"))
        self.s.hour = 5.
        self.assertTrue(self.fire("gf_shift"))
        self.assertTrue(self.fire("gf_seal"))
        self.assertFalse(self.fire("gf_shift"))
        self.assertTrue(self.fire("gf_seal"))
        self.assertEqual(self.s.items["rpm_ration"], 1)
        self.buy_bowl(6)
        self.s.flags.add("pw_house")
        self.buy_bowl(4)

    def test_residents_and_personal_standing(self):
        for name, npc in self.npcs.items():
            actor = npc.actor
            self.assertFalse(actor.essential, name)
            self.assertEqual(actor.crime_role, "guard" if actor.classname == "npc_metropolice" else "civilian", name)
            self.assertFalse(actor.hate_on_dmg, name)
        self.s.flags.update(("sq_arrived", "ws_compared"))
        self.choose(west.LEV, 0, 10)
        self.assertEqual(self.s.vars["trust."+west.LEV], 20)
        self.assertNotIn(10, [o.next for o in self.replies(west.LEV, 0)])
        self.s.flags.add("ls_confirm")
        self.choose(west.LEV, 0, 32)
        self.assertEqual(self.s.vars["trust."+west.LEV], 0)

    def test_ordinary_goods_and_kiosk_closure(self):
        def can_buy():
            return any(o.trade for o in self.replies(west.LEV, 0))
        self.assertTrue(can_buy())
        self.assertEqual(self.npcs[west.LEV].actor.vendor["list"], "rpm_ration:2;rpm_water:2")
        for item in ("rpm_water", "rpm_ration"):
            d = self.p.item(item)
            self.assertTrue(d.stackable and d.heal > 0 and d.value > 0 and not d.quest)
        for component in (west.WIRE, west.PATCH):
            self.assertTrue(self.p.item(component).quest)
        self.s.flags.add("sq_listed")
        self.assertFalse(can_buy())
        self.s.flags.add("sq_alarm")
        self.assertTrue(can_buy())
        for f in ("sq_grief", "sq_no_vendor", "ls_admitted"):
            self.s.flags.add(f)
            self.assertFalse(can_buy())
            self.s.flags.remove(f)

    def crease(self):
        return [o for o in self.replies(west.MIRA, 22) if o.actions]

    def test_trust_keeps_the_players_choice_at_the_counter(self):
        self.choose(west.MIRA, 0, 12)
        self.assertTrue(self.fire("ws_given_standing"))
        self.assertEqual(self.s.vars["trust."+west.MIRA], 18)
        self.s.items[west.SLIP] = 1  # another copy must not buy her help again
        self.assertNotIn(12, [o.next for o in self.replies(west.MIRA, 0)])
        self.fire("ws_crossed")
        self.s.map = west.SQUARE
        self.s.flags.add("sq_arrived")
        self.s.stats["int"] = 3
        self.s.items[west.BOOK] = 1
        self.assertFalse(self.fire("ws_given_standing"))
        self.assertTrue(self.fire("sq_match"))
        self.choose(west.MIRA, 20, 22)
        self.assertFalse(self.fire("sq_split", True))
        favor, = self.crease()
        logic.run_actions(favor.actions, self.s, self.p, west.MIRA)
        self.assertFalse(self.crease())
        self.assertIn("sq_crease", self.s.flags)
        self.assertFalse(self.fire("sq_match"))
        self.assertFalse(self.fire("sq_split"))
        self.assertEqual(self.s.items[west.BOOK], 1)
        self.assertNotIn("sq_checked", self.s.flags)
        # Nothing on the counter depends on either sibling remaining alive.
        self.s.dead.update((west.MIRA, west.LEV))
        self.assertTrue(self.fire("sq_stand_closed"))
        self.assertTrue(self.fire("sq_split", True))
        self.assertFalse(self.fire("sq_split", True))
        self.assertEqual(self.s.items[west.RECEIPT], 1)
        self.assertEqual(self.s.items[west.BOOK], 0)
        self.assertNotIn(22, [o.next for o in self.replies(west.MIRA, 20)])
        self.choose(west.BELA, 0, 22)
        self.choose(west.BELA, 22, 27)
        self.assertIn("sq_spared", self.s.flags)
        self.assertNotIn("sq_listed", self.s.flags)
        self.assertEqual(self.s.items[west.PAY], 1)

    def test_legacy_deeds_do_not_erase_a_witness_penalty(self):
        key = "trust."+west.MIRA
        self.s.vars[key] = -30
        self.s.map = west.SQUARE
        self.s.flags.update(("ws_given", "ws_mira_safe", "sq_arrived"))
        self.s.items[west.BOOK] = 1
        self.assertTrue(self.fire("ws_given_standing"))
        self.assertFalse(self.fire("ws_given_standing"))
        self.assertEqual(self.s.vars[key], -12)
        self.assertFalse(self.crease())
        self.s.dead.add(west.MIRA)
        self.s.flags.add("ws_amended")
        self.assertFalse(self.fire("ws_amended_standing"))

    def test_report_then_correction_does_not_buy_a_confidence(self):
        self.talk(west.MIRA)
        self.choose(west.WARD, 0, 11)
        self.choose(west.WARD, 11, 20)
        self.assertTrue(self.fire("ws_reported_standing"))
        self.assertFalse(self.fire("ws_given_standing"))
        self.assertEqual(self.s.vars["trust."+west.MIRA], -20)
        self.s.flags.add("ws_amended")
        self.assertTrue(self.fire("ws_amended_standing"))
        self.assertFalse(self.fire("ws_amended_standing"))
        self.assertEqual(self.s.vars["trust."+west.MIRA], -8)
        self.s.map = west.SQUARE
        self.s.items[west.BOOK] = 1
        self.assertFalse(self.crease())
        self.s.stats["int"] = 6
        self.assertTrue(self.fire("sq_split", True))

    def test_transfer_roll(self):
        self.assertFalse(self.fire("ws_arrival"))
        self.assertEqual(self.s.items[west.SLIP], 1)
        self.talk(west.MIRA)
        self.choose(west.MIRA, 0, 11)
        self.choose(west.MIRA, 11, 12)
        self.assertEqual(self.s.items[west.SLIP], 0)
        self.assertNotIn(10, [o.next for o in self.replies(west.WARD, 0)])
        self.s.map = west.LUGGAGE
        self.choose(west.IVO, 0, 10)
        self.choose(west.IVO, 10, 20)
        self.choose(west.IVO, 20, 11)
        self.assertEqual(self.s.quests[west.BLUE], ["active", 0])
        self.s.items[west.COPY] = 1
        self.assertFalse(self.fire("lg_found"))
        self.choose(west.IVO, 0, 12)
        self.assertNotIn(12, [o.next for o in self.replies(west.IVO, 0)])
        self.assertEqual(self.s.items[west.COPY], 0)
        self.assertEqual(self.s.items[west.PASS], 1)
        self.s.map = west.STATION
        self.assertTrue(self.fire("ws_evening_call"))
        self.assertFalse(self.fire("ws_evening_call"))
        self.choose(west.WARD, 0, 12)
        self.check_counterfoil(None)
        self.assertNotIn(12, [o.next for o in self.replies(west.WARD, 0)])
        self.assertTrue(self.fire("ws_crossed"))
        self.assertFalse(self.fire("ws_unlisted"))
        self.assertFalse(self.fire("ws_honour"))
        self.s.npc_zones.add((west.MIRA, "ws_hall"))
        self.assertTrue(self.fire("ws_honour"))
        self.assertFalse(self.fire("ws_honour"))
        self.assertIn("ws_mira_safe", self.s.flags)

    def test_collect_before_speaking(self):
        self.s.map = west.LUGGAGE
        self.s.items[west.COPY] = 1
        self.assertTrue(self.fire("lg_found"))
        self.assertFalse(self.fire("lg_found"))
        self.assertIn(west.BLUE, self.s.quests)
        self.choose(west.IVO, 0, 12)
        self.assertEqual(self.s.items[west.PASS], 1)
        self.assertNotIn(20, [o.next for o in self.replies(west.IVO, 0)])

    def check_counterfoil(self, expected, actions=None):
        states = ("open", "issued", "amended")
        available = [key for key in states if self.fire("ws_file_"+key)]
        self.assertEqual(available, [expected] if expected else [])
        if not expected:
            return
        event = self.events["ws_file_"+expected]
        self.assertEqual((event.on, event.once, event.map), ("map_enter", False, west.STATION))
        body = str(states.index(expected)+1)
        self.assertEqual(event.actions, [west.flag("ws_press_live"),
                                         west.fire("ws_press", "SetBodyGroup", body)])
        self.assertTrue(self.fire(event.id))
        if actions is not None:
            press = [a for a in actions if a.get("target") == "ws_press"]
            if expected == "open":
                self.assertEqual(press, event.actions[1:])
            else:
                self.assertEqual(press, [west.fire("ws_press", "SetAnimation", expected)])

    def test_migrate_counterfoil_from_older_station_save(self):
        for state, flags in (("open", ("ws_claimed",)),
                             ("issued", ("ws_claimed", "ws_bunk", "ws_allocated")),
                             ("amended", ("ws_amended", "ws_allocated"))):
            with self.subTest(state=state):
                self.s = logic.SimState()
                self.s.map = west.STATION
                self.s.flags.update(flags)
                self.assertEqual([f for f in west.file_press.FORMS if self.fire("ws_bind_"+f)], [state])
                self.assertEqual(set(self.s.flags), {*flags, "ws_press_live"})
                self.assertFalse(self.s.items)
                self.assertEqual(self.events["ws_bind_"+state].actions,
                                 self.events["ws_file_"+state].actions)
                self.s.events.clear()
                self.assertFalse(self.fire("ws_bind_"+state))

    def test_counterfoil_restores_without_issuing_duplicate_items(self):
        self.check_counterfoil(None)
        valid = next(o for o in self.replies(west.WARD, 0) if o.next == 10)
        self.choose(west.WARD, 0, 10)
        self.check_counterfoil("open", valid.actions)
        self.fire("ws_crossed")
        self.fire("ws_allocation")
        options = [o for n in self.npcs[west.ZORA].nodes for o in n.options if o.next == 10]
        self.assertGreaterEqual(len(options), 3)
        self.choose(west.ZORA, 0, 10)
        for opt in options:
            self.check_counterfoil("issued", opt.actions)
        self.assertEqual((self.s.items[west.BUNK], self.s.items[west.STUB]), (1, 1))
        self.s.map = west.SQUARE
        self.check_counterfoil(None)

    def test_housing_correction_keeps_the_amended_copy(self):
        self.choose(west.WARD, 0, 10)
        self.fire("ws_crossed")
        self.fire("ws_allocation")
        self.choose(west.ZORA, 0, 12)
        self.choose(west.ZORA, 12, 13)
        for n in self.npcs[west.ZORA].nodes:
            for opt in n.options:
                if opt.next == 13:
                    self.check_counterfoil("amended", opt.actions)
        self.assertNotIn(west.BUNK, self.s.items)
        self.assertNotIn(west.STUB, self.s.items)

    def test_ordinary_berth(self):
        self.choose(west.WARD, 0, 10)
        self.assertTrue(self.fire("ws_crossed"))
        self.assertTrue(self.fire("ws_left_behind"))
        self.assertEqual(self.s.items[west.SLIP], 0)
        self.assertNotIn("ws_reported", self.s.flags)
        self.assertFalse(self.fire("ws_unlisted"))
        self.assertFalse(self.fire("ws_honour"))

    def test_car_returns_are_evidence_but_do_not_identify_the_passenger(self):
        self.assertTrue(self.fire("ws_read_tally"))
        self.assertTrue(self.fire("ws_read_tally"))
        self.assertNotIn("ws_compared", self.s.flags)
        self.assertNotIn(11, [o.next for o in self.replies(west.WARD, 0)])
        self.s.map = west.LUGGAGE
        self.assertFalse(self.fire("ws_read_tally"))
        self.choose(west.IVO, 0, 10)
        self.assertNotIn("ws_sent", self.s.flags)
        self.choose(west.IVO, 10, 20)
        self.choose(west.IVO, 20, 11)
        self.assertIn("ws_sent", self.s.flags)
        self.assertEqual(self.s.quests[west.BLUE], ["active", 0])

    def test_clean_form_decodes_the_pressure_marks_without_naming_mira(self):
        self.s.stats["int"] = 3
        self.assertTrue(self.fire("ws_faint"))
        self.assertFalse(self.fire("ws_compare_forms"))
        self.assertNotIn("ws_imprint", self.s.flags)
        self.assertTrue(self.fire("ws_layout"))
        self.assertNotIn("ws_imprint", self.s.flags)
        self.assertFalse(self.fire("ws_faint"))
        self.assertTrue(self.fire("ws_compare_forms"))
        self.assertTrue(self.fire("ws_compare_forms"))
        self.assertFalse({"ws_compared", "ws_seen_tally", "ws_reported", "ws_given"} & self.s.flags)
        self.assertNotIn(11, [o.next for o in self.replies(west.WARD, 0)])
        self.assertNotIn(13, [o.next for o in self.replies(west.ZORA, 21)])
        self.assertEqual(self.s.items[west.SLIP], 1)
        self.s.map = west.LUGGAGE
        self.assertFalse(self.fire("ws_layout"))
        self.assertFalse(self.fire("ws_compare_forms"))
        self.choose(west.IVO, 0, 10)
        self.assertNotIn(west.COPY, self.s.items)
        self.assertNotIn("ws_working", self.s.flags)

    def test_reading_the_impression_respects_mortality_and_single_issue(self):
        self.s.stats["int"] = 6
        self.fire("ws_crossed")
        self.fire("ws_unlisted")
        self.assertFalse(self.fire("ws_faint"))
        self.assertTrue(self.fire("ws_compare_forms"))
        self.assertNotIn("ws_seen_tally", self.s.flags)
        self.assertNotIn("ws_form_read", self.s.flags)
        self.s.stats["int"] = 5
        self.assertFalse(self.fire("ws_faint"))
        self.assertTrue(self.fire("ws_compare_forms"))
        self.s.dead.add(west.MIRA)
        self.assertNotIn(13, [o.next for o in self.replies(west.ZORA, 21)])
        self.s.dead.clear()
        self.choose(west.ZORA, 0, 21)
        self.choose(west.ZORA, 21, 13)
        self.check_counterfoil("amended")
        self.assertEqual(self.s.items[west.SLIP], 0)
        self.assertNotIn(west.BUNK, self.s.items)
        self.assertNotIn(west.STUB, self.s.items)
        self.assertFalse(self.fire("ws_recall"))
        self.fire("ws_layout")
        self.fire("ws_read_tally")
        self.assertNotIn(13, [o.next for o in self.replies(west.ZORA, 21)])

    def test_desk_can_correct_an_unpunched_ticket_only_once(self):
        self.assertTrue(self.fire("ws_crossed"))
        self.assertTrue(self.fire("ws_unlisted"))
        self.assertTrue(self.fire("ws_left_behind"))
        self.choose(west.ZORA, 0, 21)
        self.assertNotIn(13, [o.next for o in self.replies(west.ZORA, 21)])
        self.assertTrue(self.fire("ws_read_tally"))
        self.choose(west.ZORA, 0, 21)
        self.choose(west.ZORA, 21, 13)
        self.assertTrue({"ws_allocated", "ws_amended", "ws_tally_filed"} <= self.s.flags)
        self.assertFalse(self.s.flags.intersection({"ws_bunk", "ws_meal", "ws_claimed", "ws_cleared"}))
        self.assertEqual(self.s.items[west.SLIP], 0)
        self.assertNotIn(west.BUNK, self.s.items)
        self.assertNotIn(west.STUB, self.s.items)
        self.assertFalse(self.fire("ws_allocation"))
        self.assertFalse(self.fire("ws_recall"))
        self.s.npc_zones.add((west.MIRA, "ws_hall"))
        self.assertTrue(self.fire("ws_recall"))
        self.assertTrue(self.fire("ws_amended_standing"))
        self.assertEqual(self.s.vars["trust."+west.MIRA], 12)
        self.check_counterfoil("amended")
        self.s.items[west.SLIP] = 1
        self.assertNotIn(13, [o.next for o in self.replies(west.ZORA, 21)])
        self.assertFalse(self.fire("ws_recall"))

    def test_tally_cannot_recall_an_absent_passenger(self):
        self.fire("ws_read_tally")
        self.fire("ws_crossed")
        self.fire("ws_unlisted")
        self.s.dead.add(west.MIRA)
        self.assertNotIn(13, [o.next for o in self.replies(west.ZORA, 21)])
        self.assertIn(23, [o.next for o in self.replies(west.ZORA, 21)])
        self.assertNotIn("ws_mira_safe", self.s.flags)
        self.check_counterfoil(None)

    def test_gallery_cannot_claim_twice(self):
        self.assertTrue(self.fire("ws_crossed"))
        self.assertTrue(self.fire("ws_unlisted"))
        self.assertFalse(self.fire("ws_slips"))
        self.check_counterfoil(None)
        self.assertNotIn(10, [o.next for o in self.replies(west.WARD, 0)])
        self.assertNotIn(12, [o.next for o in self.replies(west.MIRA, 0)])

    def test_report(self):
        self.assertNotIn(11, [o.next for o in self.replies(west.WARD, 0)])
        self.talk(west.MIRA)
        self.choose(west.WARD, 0, 11)
        self.choose(west.WARD, 11, 20)
        self.assertIn("ws_reported", self.s.flags)
        self.assertEqual(self.s.items[west.SLIP], 0)
        self.assertNotIn(12, [o.next for o in self.replies(west.MIRA, 0)])
        self.assertTrue(self.fire("ws_crossed"))
        self.assertFalse(self.fire("ws_honour"))

    def test_speech_24(self):
        self.s.skills["speech"] = 24
        self.assertEqual(self.choose(west.IVO, 20, 22), 23)
        self.assertNotIn("ws_working", self.s.flags)
        self.assertNotIn(west.PASS, self.s.items)
        self.assertEqual(self.choose(west.IVO, 23, 11), 11)
        self.assertIn("ws_sent", self.s.flags)

    def test_speech_25(self):
        self.s.skills["speech"] = 25
        self.assertEqual(self.choose(west.IVO, 20, 22), 22)
        self.assertIn("ws_credit", self.s.flags)
        self.assertEqual(self.s.items[west.PASS], 1)
        self.assertNotIn(22, [o.next for o in self.replies(west.IVO, 20)])
        self.choose(west.IVO, 0, 24)
        self.assertIn("ws_signed", self.s.flags)
        self.assertNotIn(24, [o.next for o in self.replies(west.IVO, 0)])

    def test_accept_one_bunk_and_one_meal(self):
        self.choose(west.WARD, 0, 10)
        self.assertFalse(self.fire("ws_allocation"))
        self.fire("ws_crossed")
        self.assertTrue(self.fire("ws_allocation"))
        self.assertEqual(self.s.quests[west.HOUSING], ["active", 0])
        self.choose(west.ZORA, 0, 14)
        self.choose(west.ZORA, 14, 15)
        self.choose(west.ZORA, 15, 10)
        self.assertEqual(self.s.items[west.BUNK], 1)
        self.assertEqual(self.s.items[west.STUB], 1)
        self.assertFalse(self.fire("ws_allocation"))
        self.assertFalse(self.fire("ws_recall"))
        for node in (0, 12, 14, 15):
            self.assertFalse({10, 13}.intersection(o.next for o in self.replies(west.ZORA, node)))

    def test_correct_the_report(self):
        self.talk(west.MIRA)
        self.choose(west.WARD, 0, 11)
        self.choose(west.WARD, 11, 20)
        self.fire("ws_crossed")
        self.assertTrue(self.fire("ws_left_behind"))
        self.assertTrue(self.fire("ws_allocation"))
        self.choose(west.ZORA, 0, 12)
        self.choose(west.ZORA, 12, 13)
        self.assertIn("ws_reported", self.s.flags)
        self.assertIn("ws_amended", self.s.flags)
        self.assertNotIn(west.BUNK, self.s.items)
        self.assertNotIn(10, [o.next for o in self.replies(west.ZORA, 0)])
        self.assertFalse(self.fire("ws_recall"))
        self.s.npc_zones.add((west.MIRA, "ws_hall"))
        self.assertTrue(self.fire("ws_recall"))
        self.assertIn("ws_mira_safe", self.s.flags)
        self.assertFalse(self.fire("ws_honour"))
        self.assertFalse(self.fire("ws_recall"))

    def test_back_stairs_and_trade_once(self):
        self.fire("ws_crossed")
        self.fire("ws_unlisted")
        self.assertFalse(self.fire("ws_allocation"))
        for to in (10, 12, 14, 22):
            self.assertNotIn(to, [o.next for o in self.replies(west.ZORA, 0)])
        self.choose(west.ZORA, 0, 21)
        self.s.items["item_healthvial"] = 2
        self.choose(west.ZORA, 0, 22)
        self.assertEqual(self.s.items["item_healthvial"], 1)
        self.assertEqual(self.s.items[west.STUB], 1)
        self.assertNotIn(22, [o.next for o in self.replies(west.ZORA, 0)])

    def find_cot(self):
        return [r for r in self.p.maps[west.SQUARE].refs if r.type == "marker"
                and r.kind == "rest" and logic.eval_conds(r.conditions, self.s)]

    def test_mail_at_a_closed_kiosk(self):
        # Find the book and use the rack even before speaking to the foreman.
        self.s.map = west.SQUARE
        case, = [r for r in self.p.maps[west.SQUARE].refs if r.name == "sq_alterations"]
        self.assertEqual((case.type, dict(case.loot_items)),
                         ("container", {west.PIN: 2, west.COUNTERFOIL: 1}))
        self.assertFalse(self.p.item(west.PIN).quest)
        self.assertTrue(self.p.item(west.PIN).stackable)
        self.assertTrue(self.fire("sq_stand_closed"))
        self.assertFalse(self.fire("sq_split", True))
        self.s.items[west.BOOK] = 1
        self.s.stats["int"] = 5
        self.assertTrue(self.fire("sq_match"))
        self.assertFalse(self.fire("sq_split", True))
        self.s.items[west.COUNTERFOIL] = 1
        self.assertFalse(self.fire("sq_match"))
        self.assertFalse(self.fire("sq_split"))
        self.assertEqual(self.s.items[west.BOOK], 1)
        self.assertTrue(self.fire("sq_split", True))
        self.assertFalse(self.fire("sq_split", True))
        self.assertEqual(self.s.items[west.BOOK], 0)
        self.assertTrue({"sq_self_cut", "sq_checked", "sq_torn", "sq_found"} <= self.s.flags)
        self.assertTrue(self.fire("sq_request"))
        self.choose(west.BELA, 0, 22)
        self.assertEqual([o.next for o in self.replies(west.BELA, 22)], [27, 26])
        self.choose(west.BELA, 22, 27)
        self.assertNotIn("sq_listed", self.s.flags)
        self.assertIn("sq_spared", self.s.flags)
        self.assertEqual(self.s.items[west.PAY], 1)
        self.assertEqual(self.s.items[west.RECEIPT], 0)
        self.assertNotIn(22, [o.next for o in self.replies(west.BELA, 0)])
        self.assertFalse(self.find_cot())

    def test_read_perforations_without_a_template(self):
        self.s.map = west.SQUARE
        self.s.stats["int"] = 6
        self.s.items[west.BOOK] = 1
        self.s.flags.add("sq_cancelled")
        self.assertFalse(self.fire("sq_match"))
        self.assertTrue(self.fire("sq_split", True))
        self.assertEqual([o.next for o in self.replies(west.BELA, 22)], [31, 26])
        self.choose(west.BELA, 22, 31)
        self.assertIn("sq_paid", self.s.flags)
        self.assertFalse(self.fire("sq_split", True))

    def test_invalid_invitation_and_death_between_handovers(self):
        self.s.map = west.SQUARE
        self.s.flags.add("sq_cot")
        self.assertTrue(self.find_cot())
        for reason in ("theft."+west.LEV, "attacked."+west.LEV, "sq_no_vendor"):
            self.s.flags.add(reason)
            self.assertFalse(self.find_cot())
            self.assertFalse(self.fire("sq_return"))
            self.assertFalse(self.fire("sq_night"))
            self.s.flags.remove(reason)
        self.s.items[west.RECEIPT] = 1
        self.s.flags.add("sq_torn")
        self.assertEqual([o.next for o in self.replies(west.BELA, 22)], [23, 26])
        self.assertTrue(self.fire("sq_stand_closed"))
        self.assertEqual([o.next for o in self.replies(west.BELA, 22)], [27, 26])

    def test_locked_without_an_invitation(self):
        self.s.map = west.SQUARE
        self.assertFalse(self.find_cot())
        self.assertFalse(self.fire("sq_latch"))
        self.assertFalse(self.fire("sq_return"))

    def check_stay(self):
        self.assertEqual([r.name for r in self.find_cot()], ["sq_news_cot"])
        self.assertTrue(self.fire("sq_latch"))
        self.assertFalse(self.fire("sq_latch"))
        self.assertTrue(self.fire("sq_return"))
        self.assertTrue(self.fire("sq_return"))
        e = self.events["sq_night"]
        self.assertEqual((e.on, e.target), ("rest", "sq_news_cot"))
        self.assertNotIn("sq_slept", self.s.flags)
        self.assertTrue(self.fire(e.id))
        self.assertIn("sq_slept", self.s.flags)
        self.assertFalse(self.fire(e.id))

    def test_saves_use_local_names(self):
        for cell, layer in self.p.maps.items():
            self.assertEqual(len(layer.refs), len({r.id for r in layer.refs}), cell)

        def place(cell, x, y, z):
            for r in self.p.maps[cell].refs:
                if r.type != "zone":
                    continue
                if (abs(x-r.pos[0]) <= r.size[0]/2 and abs(y-r.pos[1]) <= r.size[1]/2
                        and -16 <= z-r.pos[2] <= r.size[2]):
                    return r.display_name["english"]
        self.assertEqual(place(west.STATION, 0, -900, 0), "Ticket hall")
        self.assertEqual(place(west.LUGGAGE, -182, -320, 0), "Mail office")
        self.assertEqual(place(west.LUGGAGE, -173, -11, 0), "Sorting floor")
        self.assertEqual(place(west.LUGGAGE, 580, 129, 0), "Left Luggage")
        self.assertEqual(place(west.SQUARE, -354, -326, -42), "Evening Post")
        self.assertEqual(place(west.SQUARE, -1494, -477, -42), "Tram repair yard")
        self.assertEqual(place(west.SQUARE, 0, 268, 228), "Terez Overpass")
        self.assertEqual(place(west.SQUARE, 0, 268, -48), "West Station Square")

        self.assertEqual(place(west.PUMP, -420, 200, 2), "Duty office")
        self.assertEqual(place(west.PUMP, 548, 200, -126), "Intake")
        self.assertEqual(place(west.LANDING, 990, 240, 165), "Front room")
        self.assertEqual(place(west.LANDING, 990, 240, 5), "Canteen")
        self.assertEqual(place(west.NINE, 440, 0, -48), "Canal bridge")
        self.assertEqual(place(west.NINE, 440, 0, -264), "Canal Nine")
        self.assertEqual(place(west.ROAD, -14777, 4987, 96), "Freight underpass")
        self.assertEqual(place(west.ROAD, -147, 4147, 57), "Works junction")
        self.assertEqual(place(west.ROAD, 510, -11520, 64), "East checkpoint")
        self.assertEqual(place(west.ROAD, -4100, -1330, 7), "Drainage walk")
        self.assertEqual(place(west.ROAD, 975, 9560, 361), "East road")

    def test_bunk_stub_unlock_and_return(self):
        self.test_accept_one_bunk_and_one_meal()
        self.s.map = west.LANDING
        self.assertFalse(self.fire("ls_dorm_back"))
        self.assertFalse(self.fire("ls_spare"))
        self.choose(west.OSKAR, 0, 10)
        self.assertEqual(self.s.items[west.BUNK], 0)
        self.assertTrue(self.fire("ls_dorm_key"))
        self.assertFalse(self.fire("ls_dorm_key"))
        self.assertTrue(self.fire("ls_dorm_back"))
        self.assertTrue(self.fire("ls_slept"))
        self.choose(west.HANA, 0, 10)
        self.choose(west.HANA, 10, 11)
        self.assertEqual(self.s.items[west.SOUP], 1)
        self.assertEqual(self.s.items[west.STUB], 0)
        self.assertFalse(any(r.next == 11 for r in self.replies(west.HANA, 10)))
        self.assertFalse(any(r.next == 15 for r in self.replies(west.HANA, 13)))

    def deliver_book(self):
        self.s.map = west.SQUARE
        self.s.items[west.BOOK] = 1
        self.assertTrue(self.fire("sq_pickup"))
        self.assertTrue(self.fire("sq_request"))
        self.choose(west.BELA, 0, 20)
        self.choose(west.BELA, 20, 21)
        self.choose(west.BELA, 21, 25)
        self.assertTrue(self.fire("ls_lead_sq_found"))
        self.s.map = west.LANDING

    def test_collection_cannot_be_renewed_at_midnight(self):
        self.s.day, self.s.hour = 6, 21.
        self.deliver_book()
        deadline = self.s.vars["sq_collection"]
        self.assertEqual(deadline, 7*1440+360)
        self.s.day, self.s.hour = 7, 5.99
        self.assertFalse(self.fire("sq_expiry"))
        self.assertIn(12, [o.next for o in self.replies(west.HANA, 10)])
        self.s.hour = 6.
        self.assertFalse(self.fire("sq_old_ticket"))
        self.assertTrue(self.fire("sq_expiry"))
        self.assertNotIn(12, [o.next for o in self.replies(west.HANA, 10)])
        before = self.s.items.get("rpm_ration", 0)
        self.choose(west.HANA, 10, 16)
        self.choose(west.HANA, 16, 17)
        self.assertEqual(self.s.items["rpm_ration"], before+1)
        self.assertEqual(self.s.items[west.PAY], 0)
        self.assertFalse(any(o.next == 17 for o in self.replies(west.HANA, 16)))

    def landing_at_door(self):
        return {r.npc or r.name for r in self.p.maps[west.LANDING].refs
                if (r.type == "npc" or r.name == "ls_letter") and logic.eval_conds(r.conditions, self.s)}

    def test_police_or_letter_on_the_landing(self):
        self.deliver_book()
        self.assertTrue(self.fire("ls_lock"))
        self.assertFalse(self.fire("ls_reply"))
        self.assertFalse(self.fire("ls_evacuated"))
        common = {west.HANA, west.OSKAR, west.ROSA, AGNES, MARTA}
        self.assertEqual(self.landing_at_door(), common | {west.CONSTABLE})
        self.s.map = west.SQUARE
        self.choose(west.LEV, 0, 25)
        self.s.map = west.LANDING
        self.assertEqual(self.landing_at_door(), common | {"ls_letter"})
        self.assertTrue(self.fire("ls_evacuated"))
        self.assertIn("ls_resolved", self.s.flags)

    def test_inspection_is_paid_only_once(self):
        self.deliver_book()
        before = self.s.items.get("rpm_credits", 0)
        self.choose(west.CONSTABLE, 0, 12)
        self.assertTrue(self.fire("ls_outcome"))
        self.assertFalse(any(o.next == 12 for o in self.replies(west.CONSTABLE, 0)))
        self.assertEqual(self.s.items["rpm_credits"], before+7)
        self.assertNotIn(west.CONSTABLE, self.landing_at_door())

    def test_lev_after_a_confirmation_cannot_evac_malin(self):
        self.deliver_book()
        self.choose(west.CONSTABLE, 0, 12)
        self.assertTrue(self.fire("ls_outcome"))
        self.assertIn(23, [o.next for o in self.replies(west.OSKAR, 0)])
        self.s.map = west.SQUARE
        self.assertFalse({25, 34, 35}.intersection(o.next for o in self.replies(west.LEV, 0)))
        self.choose(west.LEV, 0, 32)
        self.choose(west.LEV, 32, 33)
        self.assertTrue({"ls_others", "ls_admitted"} <= self.s.flags)
        self.assertNotIn("sq_alarm", self.s.flags)
        self.assertNotIn(32, [o.next for o in self.replies(west.LEV, 0)])
        self.s.map = west.LANDING
        # A legacy save can have both flags. No paper, no rescue, no second patrol.
        for alarm in (False, True):
            if alarm:
                self.s.flags.update(("sq_alarm", "ls_gone"))
            self.assertFalse(self.fire("ls_evacuated"))
            self.assertEqual(self.landing_at_door(), {west.HANA, west.OSKAR, west.ROSA, AGNES, MARTA})
            self.assertNotIn(24, [o.next for o in self.replies(west.OSKAR, 0)])
            self.assertNotIn(35, [o.next for o in self.replies(west.LEV, 0)])

    def test_tag_buys_time_for_the_laundry_route(self):
        self.deliver_book()
        self.s.items[west.BUNK] = 1
        self.choose(west.CONSTABLE, 0, 11)
        self.assertTrue(self.fire("ls_outcome"))
        self.assertNotIn(21, [o.next for o in self.replies(west.OSKAR, 0)])
        self.assertNotIn("ls_letter", self.landing_at_door())
        self.s.map = west.SQUARE
        self.assertNotIn(25, [o.next for o in self.replies(west.LEV, 0)])
        self.choose(west.LEV, 0, 34)
        self.assertNotIn(34, [o.next for o in self.replies(west.LEV, 0)])
        self.s.map = west.LANDING
        self.assertIn(24, [o.next for o in self.replies(west.OSKAR, 0)])
        self.assertEqual(self.landing_at_door(),
                         {west.HANA, west.OSKAR, west.ROSA, AGNES, MARTA, "ls_letter"})
        self.assertTrue(self.fire("ls_evacuated"))
        self.s.map = west.SQUARE
        self.choose(west.LEV, 0, 35)
        self.assertIn("ls_safe", self.s.flags)
        self.assertNotIn(35, [o.next for o in self.replies(west.LEV, 0)])

    def test_no_letters_from_the_dead(self):
        self.s.map = west.LANDING
        self.assertTrue(self.fire("ls_end"))
        self.deliver_book()
        self.assertNotIn(25, [o.next for o in self.replies(west.LEV, 0)])
        self.s.flags.add("sq_alarm")
        self.assertNotIn("ls_letter", self.landing_at_door())
        self.assertFalse(self.fire("ls_evacuated"))

    def test_bela_does_not_offer_a_departed_van(self):
        self.s.hour = 2.
        self.deliver_book()
        def greetings():
            return [n.id for n in self.npcs[west.BELA].nodes
                    if n.greeting and logic.eval_conds(n.greeting, self.s)]
        self.assertEqual(greetings(), [27])
        self.s.hour = 6.
        self.assertTrue(self.fire("sq_expiry"))
        self.assertEqual(greetings(), [30])
        self.s.map = west.SQUARE
        self.assertTrue(self.fire("sq_no_van"))
        self.assertEqual(greetings(), [28])
        self.s.flags.add("ds_lift")
        self.assertEqual(greetings(), [29])

    def test_cancelled_run_leaves_car_and_honours_meal(self):
        self.s.map = west.SQUARE
        self.assertTrue(self.fire("sq_cancel_run"))
        self.s.flags.add("sq_torn")
        self.s.items[west.RECEIPT] = 1
        self.assertFalse(any(o.next == 23 for o in self.replies(west.BELA, 22)))
        self.choose(west.BELA, 22, 31)
        self.assertEqual(self.s.items[west.PAY], 1)
        self.assertFalse(any(o.actions for o in self.replies(west.KAREL, 12)))
        self.s.flags.add("sq_van_left")  # last boarding already passed
        self.assertFalse(self.fire("sq_no_van"))
        self.s.map = west.DISPATCH
        self.assertFalse(self.fire("ds_vehicle"))
        self.assertNotIn("ds_parked", self.s.flags)

    def test_driver_does_not_wait_in_the_square_after_arrival(self):
        self.assertTrue(self.npcs[west.KAREL].actor.shared_vitals)
        self.assertTrue(self.npcs[west.ROSA].actor.shared_vitals)
        def cells():
            return [m for m, layer in self.p.maps.items() for ref in layer.refs
                    if ref.npc == west.KAREL and logic.eval_conds(ref.conditions, self.s)]
        self.assertEqual(cells(), [west.SQUARE])
        self.s.map = west.DISPATCH
        self.assertFalse(self.fire("ds_vehicle"))
        self.assertTrue(self.fire("ds_ride"))
        self.assertEqual(cells(), [west.DISPATCH])
        self.assertTrue(self.fire("ds_vehicle"))
        self.s.map = west.SQUARE
        self.assertTrue(self.fire("sq_no_van"))
        self.assertEqual(cells(), [west.DISPATCH])

    def test_arrive_on_foot_after_a_missed_run(self):
        self.s.map = west.DISPATCH
        self.s.flags.update(("sq_van_left", "sq_paid"))
        self.assertTrue(self.fire("ds_vehicle"))
        def greeting():
            return [n.id for n in self.npcs[west.KAREL].nodes
                    if n.greeting and logic.eval_conds(n.greeting, self.s)]
        self.assertEqual(greeting(), [18])
        self.s.flags.add("ds_lift")
        self.assertEqual(greeting(), [14])
        self.s.flags.add("ds_met")
        self.assertEqual(greeting(), [15])

    def test_vehicle_uses_roll_not_spent_meal(self):
        self.s.hour = 2.
        self.assertFalse(any(o.next == 12 for o in self.replies(west.KAREL, 0)))
        self.deliver_book()
        self.choose(west.HANA, 10, 12)
        self.assertEqual(self.s.items[west.PAY], 0)
        self.s.map = west.SQUARE
        self.choose(west.KAREL, 0, 12)
        choices = self.replies(west.KAREL, 12)
        self.assertEqual(len(choices), 2)
        self.assertEqual(choices[0].actions, [west.fire("rpm_d_ride_mail_travel", "ChangeLevel")])
        self.assertFalse(choices[1].actions)
        self.assertFalse(self.fire("ds_ride"))
        self.assertNotIn("ds_lift", self.s.flags)
        self.s.hour = 6.
        self.assertFalse(any(o.actions for o in self.replies(west.KAREL, 12)))
        self.s.map = west.DISPATCH
        self.assertEqual(self.events["ds_ride"].target, "rpm_d_ride_mail")
        self.assertEqual(self.events["ds_ride"].on, "arrival")
        self.assertTrue(self.fire("ds_ride"))
        self.assertFalse(self.fire("ds_ride"))
        self.assertTrue({"ds_lift", "sq_van_left"} <= self.s.flags)

    def found_envelope(self):
        self.s.map = west.DISPATCH
        self.s.items[west.LETTER] = 1
        self.assertTrue(self.fire("ds_pickup"))
        self.assertTrue(self.fire("ds_job"))
        self.assertIn(west.LOST_POST, self.s.quests)

    def test_return_box_needs_a_second_press_and_cannot_pay_twice(self):
        self.found_envelope()
        event = self.events["ds_file"]
        self.assertEqual((event.on, event.target), ("confirm_use", "ds_box"))
        self.assertIn("address", event.prompt["english"])
        self.assertEqual(model.Event.from_dict(event.to_dict()).prompt, event.prompt)
        self.assertFalse(self.fire("ds_file"))
        self.assertNotIn("ds_file", self.s.events)
        self.assertEqual(self.s.items[west.LETTER], 1)
        before = self.s.items.get("rpm_credits", 0)
        self.assertTrue(self.fire("ds_file", confirmed=True))
        self.assertFalse(self.fire("ds_file", confirmed=True))
        self.assertEqual(self.s.items["rpm_credits"], before+9)
        self.assertEqual(self.s.items[west.LETTER], 0)
        self.assertFalse(self.replies(west.TIBOR, 20)[0].actions)
        self.assertNotIn("ds_called", self.s.flags)
        self.assertTrue(self.fire("ds_summons"))
        cells = [name for name, layer in self.p.maps.items() for r in layer.refs
                 if r.npc == west.ROSA and logic.eval_conds(r.conditions, self.s)]
        self.assertEqual(cells, [west.DISPATCH])
        self.assertNotIn(west.ROSA, self.landing_at_door())

    def test_mail_worker_or_speech_opens_both_gates(self):
        self.s.map = west.DISPATCH
        self.choose(west.TIBOR, 0, 10)
        self.choose(west.TIBOR, 10, 11)
        self.choose(west.TIBOR, 11, 12)
        self.s.skills["speech"] = 29
        self.assertFalse(any(o.next == 13 for o in self.replies(west.TIBOR, 12)))
        self.s.skills["speech"] = 30
        self.choose(west.TIBOR, 12, 13)
        self.assertTrue(self.fire("ds_reopen"))
        self.s.items[west.LETTER] = 1
        self.assertTrue(self.fire("ds_pickup"))
        self.assertFalse(self.fire("ds_job"))
        self.choose(west.TIBOR, 0, 20)
        self.choose(west.TIBOR, 20, 21)
        self.assertFalse(self.fire("ds_file", confirmed=True))
        self.assertIn("ds_filed", self.s.flags)

    def test_winding_room_both_ways_in(self):
        self.s.map = west.SQUARE
        self.s.skills["repair"] = 29
        self.assertTrue(self.fire("sq_dead_fuse"))
        self.assertFalse(self.fire("sq_rewire"))
        self.assertFalse(self.fire("sq_reopen"))
        self.assertTrue(self.fire("sq_release"))
        self.s.skills["repair"] = 30
        self.assertFalse(self.fire("sq_rewire"))
        self.assertTrue(self.fire("sq_reopen"))
        self.assertIn("sq_inside", self.s.flags)
        # A second character approaches the control without crawling.
        self.s = logic.SimState()
        self.s.map = west.SQUARE
        self.s.skills["repair"] = 30
        self.assertFalse(self.fire("sq_dead_fuse"))
        self.assertTrue(self.fire("sq_rewire"))
        self.assertFalse(self.fire("sq_release"))
        self.assertIn("sq_rewired", self.s.flags)
        for cell in (west.STATION, west.SQUARE, west.SQUARE):
            self.s.map = cell
            self.assertEqual(self.fire("sq_reopen"), cell == west.SQUARE)

    def test_winding_room_supply_is_not_inventory_or_gate_state(self):
        self.s.map = west.SQUARE
        self.s.items["item_healthvial"] = 1
        self.assertFalse(self.fire("sq_used_kit"))
        self.assertFalse(self.fire("sq_dressing_tray"))
        self.assertFalse(self.fire("sq_last_vial"))
        self.assertNotIn("sq_vial", self.s.flags)
        self.assertTrue(self.fire("sq_last_vial", True))
        self.assertEqual(self.s.items["item_healthvial"], 2)
        self.assertTrue(self.fire("sq_release"))
        self.s.items["item_healthvial"] = 0
        self.assertTrue(self.fire("sq_reopen"))
        self.assertTrue(self.fire("sq_used_kit"))
        self.assertFalse(self.fire("sq_last_vial", True))
        for cell in (west.STATION, west.SQUARE, west.SQUARE):
            self.s.map = cell
            self.assertEqual(self.fire("sq_dressing_tray"), cell == west.SQUARE)
        self.assertEqual(self.s.items["item_healthvial"], 0)

    def test_exposed_kiosk_and_private_delivery(self):
        self.deliver_book()
        self.found_envelope()
        self.s.map = west.SQUARE
        self.choose(west.LEV, 0, 38)
        self.assertFalse(any(o.next == 37 for o in self.replies(west.LEV, 36)))
        self.s.map = west.LANDING
        self.choose(west.ROSA, 0, 10)
        self.choose(west.ROSA, 10, 12)
        self.assertTrue({"ds_private", "ds_closed", "ds_asked", "ls_key"} <= self.s.flags)
        self.assertEqual(self.s.items[west.LETTER], 0)
        self.s.map = west.DISPATCH
        self.assertFalse(self.fire("ds_summons"))
        self.assertFalse(self.fire("ds_file", confirmed=True))

    def test_leave_letter_at_kiosk(self):
        self.found_envelope()
        self.s.map = west.SQUARE
        self.choose(west.LEV, 0, 36)
        self.choose(west.LEV, 36, 37)
        self.assertTrue({"ds_kiosk", "sq_cot", "ds_closed"} <= self.s.flags)
        self.assertFalse(any(o.next == 37 for o in self.replies(west.LEV, 36)))
        self.assertFalse(any(o.next == 10 for o in self.replies(west.ROSA, 0)))

    def bleed(self):
        self.s.map = west.NINE
        self.assertTrue(self.fire("n9_off"))
        self.assertTrue(self.fire("pw_take_job"))
        self.assertFalse(self.fire("n9_bottle"))
        self.s.map = west.PUMP
        self.assertTrue(self.fire("pw_locked_yard"))
        self.assertTrue(self.fire("pw_vent"))
        self.assertFalse(self.fire("pw_vent"))
        self.assertFalse(self.fire("pw_feed_yard"))

    def test_repair_gate_and_exclusive_feed(self):
        self.bleed()
        self.choose(west.EMIL, 19, 20)
        self.assertTrue(self.fire("pw_no_parts"))
        self.s.items[west.PATCH] = 1
        self.s.skills["repair"] = 39
        self.assertTrue(self.fire("pw_spare"))
        self.assertTrue(self.fire("pw_no_skill"))
        self.assertFalse(self.fire("pw_rebuild"))
        self.s.skills["repair"] = 40
        self.assertTrue(self.fire("pw_rebuild"))
        self.assertEqual(self.s.items[west.PATCH], 0)
        self.assertTrue({"pw_rail", "pw_house", "pw_tie"}.issubset(self.s.flags))
        for event in ("pw_feed_c", "pw_feed_yard", "pw_relay", "pw_no_parts"):
            self.assertFalse(self.fire(event))
        before = self.s.items.get("rpm_credits", 0)
        self.choose(west.EMIL, 33, 41)
        self.assertEqual(self.s.items["rpm_credits"], before+18)
        self.assertFalse(any(o.next == 41 for o in self.replies(west.EMIL, 33)))
        self.s.map = west.NINE
        before = self.s.items.get("rpm_water", 0)
        self.assertTrue(self.fire("n9_flow"))
        self.assertTrue(self.fire("n9_bottle"))
        self.assertTrue(self.fire("n9_flow"))
        self.assertFalse(self.fire("n9_bottle"))
        self.assertEqual(self.s.items["rpm_water"], before+1)
        self.s.map = west.LANDING
        self.choose(west.OSKAR, 0, 13)
        self.assertTrue(self.fire("ls_dorm_key"))
        before = self.s.items["rpm_credits"]
        self.choose(west.HANA, 10, 14)
        self.assertEqual(self.s.items["rpm_credits"], before-3)

    def test_dead_extension_does_not_answer_the_live_line(self):
        self.assertTrue(self.fire("ws_extension"))
        self.assertFalse(self.fire("ws_extension"))
        self.assertFalse({"ws_phone", "sq_ring", "lg_answered", "ls_signal"} & self.s.flags)
        self.s.map = west.LUGGAGE
        self.s.flags.add("ws_through")
        self.assertTrue(self.fire("lg_ringing"))
        self.assertTrue(self.fire("lg_receive"))
        self.s.map = west.STATION
        self.s.events.discard("ws_extension")
        self.assertFalse(self.fire("ws_extension"))

    def test_caller_not_lev_gives_the_signal(self):
        self.s.map = west.LUGGAGE
        self.assertTrue(self.fire("lg_dead_line"))
        self.assertFalse(self.fire("lg_ringing"))
        self.assertFalse(self.fire("lg_receive"))
        self.s.flags.update(("ws_phone", "ws_through"))
        self.s.map = west.SQUARE
        self.choose(west.LEV, 0, 30)
        self.assertIn("sq_ring", self.s.flags)
        self.assertNotIn("ls_lead_sq_ring", self.events)
        self.assertNotIn("ls_signal", self.s.flags)
        self.assertNotIn(16, [o.next for o in self.replies(west.MALIN, 0)])
        self.s.map = west.LUGGAGE
        self.assertFalse(self.fire("lg_receive"))
        self.assertTrue(self.fire("lg_ringing"))
        self.assertTrue(self.fire("lg_receive"))
        self.assertFalse(self.fire("lg_receive"))
        self.assertFalse(self.fire("lg_ringing"))
        self.assertTrue(self.fire("ls_lead_lg_answered"))
        self.assertTrue(self.fire("lg_hook"))
        self.s.map = west.LANDING
        self.assertTrue(self.fire("ls_reply"))
        self.assertEqual(self.choose(west.MALIN, 0, 16), 16)
        self.assertNotIn(16, [o.next for o in self.replies(west.MALIN, 0)])

    def test_wrong_time_or_empty_flat_does_not_call(self):
        self.s.map = west.LUGGAGE
        self.s.flags.add("ws_through")
        self.assertTrue(self.fire("lg_ringing"))
        for blocked in ("ls_signal", "ls_resolved", "ls_lost", "sq_listed"):
            self.s.flags.add(blocked)
            self.assertFalse(self.fire("lg_ringing"), blocked)
            self.assertFalse(self.fire("lg_receive"), blocked)
            self.s.flags.remove(blocked)
        self.assertTrue(self.fire("lg_receive"))
        self.assertTrue(self.fire("ls_lead_lg_answered"))

    def connect_square_phone(self):
        self.s.map = west.SQUARE
        self.s.flags.add("ws_through")
        self.s.stats["int"] = 5
        self.s.skills["repair"] = 30
        self.assertFalse(self.fire("sq_test_receive"))
        self.assertTrue(self.fire("sq_patch"))

    def test_dead_phone_allows_asking_about_the_signal(self):
        self.s.map = west.SQUARE
        self.s.flags.add("ws_through")
        self.s.stats["int"] = 4
        self.s.skills["repair"] = 14
        self.assertNotIn(30, [o.next for o in self.replies(west.LEV, 0)])
        self.assertTrue(self.fire("sq_cut_pair"))
        self.assertEqual(self.choose(west.LEV, 0, 30), 30)
        self.assertFalse(self.fire("sq_test_leads"))
        self.assertTrue(self.fire("sq_patch"))
        self.assertTrue(self.fire("sq_test_ring"))
        self.assertTrue(self.fire("sq_test_receive"))
        self.assertNotIn(30, [o.next for o in self.replies(west.LEV, 0)])

    def test_lever_is_restored_without_a_second_click_or_call(self):
        from wire_court import LEVER
        stages = [(a.get("target"), a.get("value")) for a in self.events["sq_patch"].actions]
        self.assertIn((LEVER, "Down"), stages)
        self.assertIn(("sq_pair_click", ""), stages)
        self.connect_square_phone()
        self.assertTrue(self.fire("sq_test_hook"))
        restore = [a for a in self.events["sq_test_hook"].actions if a.get("target") == LEVER]
        self.assertEqual([a["value"] for a in restore], ["idleDown"])
        self.assertNotIn("sq_pair_click", [a.get("target") for a in self.events["sq_test_hook"].actions])

    def test_cut_wires_can_be_traced_three_ways(self):
        self.s.map = west.SQUARE
        self.s.stats["int"] = 5
        self.s.skills["repair"] = 29
        self.assertTrue(self.fire("sq_cut_pair"))
        self.assertTrue(self.fire("sq_test_leads"))
        self.assertFalse(self.fire("sq_patch"))
        for route in ("int", "repair", "hint"):
            with self.subTest(route=route):
                self.s.stats["int"] = 5 + int(route == "int")
                self.s.skills["repair"] = 29 + int(route == "repair")
                if route == "hint":
                    self.s.flags.add("sq_ring")
                self.assertFalse(self.fire("sq_test_leads"))
                self.assertTrue(self.fire("sq_patch"))
                self.assertFalse(self.fire("sq_cut_pair"))
                self.assertFalse(self.fire("sq_patch"))
                self.assertFalse(self.fire("sq_test_ring"))
                self.assertFalse(self.fire("sq_test_receive"))
                self.s.flags.remove("sq_patched")
                self.s.events.remove("sq_patch")

    def test_first_receiver_on_either_side_owns_the_only_call(self):
        self.connect_square_phone()
        self.assertTrue(self.fire("sq_test_ring"))
        self.assertFalse(self.fire("sq_test_ring"))
        self.assertNotIn("ls_signal", self.s.flags)
        self.assertTrue(self.fire("sq_test_receive"))
        self.assertTrue({"lg_answered", "sq_pair_heard"} <= self.s.flags)
        self.s.map = west.LUGGAGE
        self.s.flags.add("lg_rang")
        self.assertFalse(self.fire("lg_ringing"))
        self.assertFalse(self.fire("lg_receive"))
        self.assertTrue(self.fire("ls_lead_lg_answered"))
        self.assertEqual(self.s.quests[west.LOOP], ["active", 0])
        self.s.map = west.SQUARE
        self.assertTrue(self.fire("sq_test_hook"))
        self.assertFalse(self.fire("sq_test_receive"))
        self.s.map = west.LANDING
        self.assertTrue(self.fire("ls_reply"))

    def test_call_taken_in_sorting_office_never_repeats_outside(self):
        self.connect_square_phone()
        self.s.map = west.LUGGAGE
        self.assertTrue(self.fire("lg_ringing"))
        self.assertTrue(self.fire("lg_receive"))
        self.s.map = west.SQUARE
        self.assertFalse(self.fire("sq_test_ring"))
        self.assertFalse(self.fire("sq_test_receive"))
        self.assertNotIn("sq_pair_heard", self.s.flags)

    def test_warning_is_personal_and_requires_an_answer(self):
        self.deliver_book()
        self.s.map = west.SQUARE
        self.assertTrue(self.fire("sq_stand_closed"))
        self.assertFalse(self.fire("sq_call_malin", confirmed=True))
        self.connect_square_phone()
        self.assertFalse(self.fire("sq_test_ring"))
        self.assertFalse(self.fire("sq_call_malin"))
        self.assertNotIn("sq_wire_alarm", self.s.flags)
        self.assertTrue(self.fire("sq_call_malin", confirmed=True))
        self.assertFalse(self.fire("sq_call_malin", confirmed=True))
        self.assertNotIn("sq_alarm", self.s.flags)
        self.s.map = west.CHEMIST
        self.assertFalse(self.fire("rx_hide"))
        self.assertTrue(self.fire("rx_search"))
        self.s.map = west.LANDING
        self.assertIn("ls_letter", self.landing_at_door())
        self.assertFalse({west.MALIN, west.CONSTABLE} & self.landing_at_door())
        self.assertNotIn(21, [o.next for o in self.replies(west.OSKAR, 0)])
        self.assertIn(24, [o.next for o in self.replies(west.OSKAR, 0)])
        self.assertFalse(self.fire("ls_evacuated"))
        self.assertTrue(self.fire("ls_wire_evacuated"))
        self.assertTrue({"ls_gone", "ls_resolved"} <= self.s.flags)

    def test_newsstand_can_warn_the_rest_after_a_private_call(self):
        self.deliver_book()
        self.connect_square_phone()
        self.assertTrue(self.fire("sq_call_malin", confirmed=True))
        self.choose(west.LEV, 0, 25)
        self.s.map = west.CHEMIST
        self.assertTrue(self.fire("rx_hide"))
        self.assertFalse(self.fire("rx_search"))
        self.s.map = west.LANDING
        self.assertFalse(self.fire("ls_evacuated"))
        self.assertTrue(self.fire("ls_wire_evacuated"))
        self.s.map = west.SQUARE
        self.choose(west.LEV, 0, 35)
        self.assertIn("ls_safe", self.s.flags)

    def test_switch_does_not_undo_a_death_or_completed_patrol(self):
        self.deliver_book()
        self.connect_square_phone()
        for flag in ("ls_lost", "ls_confirm", "ls_clear", "sq_alarm"):
            self.s.flags.add(flag)
            self.assertFalse(self.fire("sq_call_malin", confirmed=True), flag)
            self.s.flags.remove(flag)
        self.s.map = west.LANDING
        self.assertTrue(self.fire("ls_end"))
        self.s.flags.add("sq_wire_alarm")
        self.assertFalse(self.fire("ls_wire_evacuated"))
        self.assertNotIn("ls_letter", self.landing_at_door())

    def test_pickup_subtitles_and_bell_match_the_phone(self):
        import cast
        from luggage import LINE_WORDS, left_luggage
        room = left_luggage()
        entities = "\n".join(room.entities)
        for tag in ("lg_phone", "lg_handset", "lg_line", "lg_bell"):
            self.assertEqual(entities.count(f'"targetname" "{tag}"'), 1)
        for i, (t, length, text) in enumerate(LINE_WORDS):
            self.assertIn(f'"targetname" "lg_words{i}"', entities)
            self.assertGreater(length, 1)
            self.assertTrue(any(a.get("target") == f"lg_words{i}" and a["delay"] == t
                                for a in self.events["lg_receive"].actions))
        record = json.loads((TAKES / "lines.json").read_bytes())["malin_line"]
        self.assertEqual(record["text"], " ".join(row[-1] for row in LINE_WORDS))
        self.assertEqual(record["pcm"], audio.audio_hash(TAKES / "malin_line.wav"))
        bell = cast.double_ring()
        self.assertLess(np.abs(bell).max(), .95)
        for start in (0., 1.56):
            burst = bell[int(start*cast.RATE):int((start+.6)*cast.RATE)]
            self.assertGreater(np.std(burst), .06)
        self.assertLess(np.std(bell[int(1.26*cast.RATE):int(1.54*cast.RATE)]), .003)

    def test_safe_address_and_relay_trade(self):
        self.bleed()
        self.choose(west.EMIL, 19, 20)
        self.choose(west.EMIL, 20, 24)
        self.choose(west.EMIL, 24, 25)
        self.assertTrue(self.fire("ls_lead_pw_address"))
        self.s.map = west.LANDING
        self.assertTrue(self.fire("ls_reply"))
        self.assertTrue(self.fire("ls_malin_key"))
        self.assertTrue(self.fire("ls_visit"))
        self.assertFalse(self.fire("ls_lead_sq_found"))
        self.s.items[west.BOOK] = 1
        self.choose(west.MALIN, 0, 12)
        self.assertEqual(self.s.items[west.RECEIPT], 1)
        self.assertEqual(self.s.items[west.BOOK], 0)
        self.choose(west.MALIN, 12, 20)
        self.choose(west.MALIN, 20, 21)
        self.assertEqual(self.s.items[west.WIRE], 1)
        self.assertNotIn(20, [o.next for o in self.replies(west.MALIN, 0)])
        self.s.map = west.PUMP
        self.s.skills["repair"] = 50
        self.s.items[west.PATCH] = 1
        self.assertFalse(self.fire("pw_rebuild"))
        self.assertTrue(self.fire("pw_relay"))
        self.assertEqual(self.s.items[west.WIRE], 0)
        self.assertEqual(self.s.items[west.PATCH], 1)

    def test_loss_of_operators_does_not_break_access(self):
        self.bleed()
        self.s.zone = "pw_desk"
        self.assertFalse(self.fire("pw_office"))
        self.s.dead.update((west.EMIL, west.OSKAR))
        self.s.zone = ""
        self.assertFalse(self.fire("pw_office"))
        self.s.zone = "pw_desk"
        self.assertTrue(self.fire("pw_office"))
        self.assertTrue(self.fire("pw_feed_c"))
        self.assertFalse(self.fire("pw_feed_yard"))
        self.s.map = west.LANDING
        self.s.items[west.BUNK] = 1
        self.assertTrue(self.fire("ls_spare"))
        self.assertTrue(self.fire("ls_dorm_key"))
        self.assertEqual(self.s.items[west.BUNK], 0)

    def test_letter_is_an_independent_lead(self):
        self.s.map = west.LANDING
        self.assertTrue(self.fire("ls_unknown"))
        self.assertFalse(self.fire("ls_reply"))
        self.s.items["c27_fold"] = 1
        self.assertTrue(self.fire("ls_tide"))
        self.s.items["c27_fold"] = 0
        self.assertTrue(self.fire("ls_lead_ls_letter_found"))
        self.assertTrue(self.fire("ls_reply"))
        self.assertNotIn("pw_asked", self.s.flags)
        self.assertNotIn("sq_found", self.s.flags)
        self.assertTrue(self.fire("ls_visit"))
        self.assertFalse(self.fire("ls_tide"))

    def test_yard_cuts_supply(self):
        self.bleed()
        self.choose(west.EMIL, 19, 20)
        self.assertFalse(self.fire("pw_held_yard"))
        self.assertTrue(self.fire("pw_feed_yard"))
        self.assertTrue(self.fire("pw_held_tie"))
        self.assertNotIn("pw_house", self.s.flags)
        self.s.map = west.NINE
        self.assertTrue(self.fire("n9_cut"))
        self.assertFalse(self.fire("n9_flow"))
        self.assertFalse(self.fire("n9_bottle"))
        self.s.map = west.LANDING
        self.s.items["rpm_credits"] = 4
        self.assertFalse(any(o.next == 14 for o in self.replies(west.HANA, 10)))
        self.assertFalse(any(o.next == 13 for o in self.replies(west.OSKAR, 0)))

    def test_marker_mesh(self):
        p, normals, uv, tri = rail_sock.mesh()
        self.assertLessEqual(len(tri), 1000)
        self.assertTrue(np.isfinite(uv).all())
        np.testing.assert_allclose(np.linalg.norm(normals, axis=1), 1.)
        # Close the UV cut in position space. Each half-edge must have a twin.
        _, indices = np.unique(p.round(5), axis=0, return_inverse=True)
        faces = indices.reshape(-1)[tri]
        edges = Counter((x, y) for face in faces for x, y in zip(face, np.roll(face, -1)))
        self.assertTrue(all(x != y and count == 1 and edges[y, x] == 1
                            for (x, y), count in edges.items()))
        a, b, c = p[tri].transpose(1, 0, 2)
        self.assertGreater(np.sum(a*np.cross(b, c)), 0)

    def test_square_handover_from_carts(self):
        self.s.map = west.SQUARE
        self.s.items[west.PASS] = 1
        self.choose(west.BELA, 0, 14)
        self.choose(west.BELA, 14, 12)
        self.assertEqual(self.s.quests[west.RUN], ["active", 0])
        self.assertNotIn(14, [r.next for r in self.replies(west.BELA, 0)])
        self.s.items[west.BOOK] = 1
        self.assertTrue(self.fire("sq_pickup"))
        self.assertFalse(self.fire("sq_request"))
        self.choose(west.LEV, 0, 21)
        self.choose(west.LEV, 21, 22)
        self.choose(west.LEV, 22, 23)
        self.assertEqual(self.s.items[west.RECEIPT], 1)
        self.assertEqual(self.s.items[west.BOOK], 0)
        self.assertNotIn(21, [o.next for o in self.replies(west.LEV, 0)])
        self.assertNotIn(20, [o.next for o in self.replies(west.BELA, 0)])
        self.choose(west.BELA, 0, 22)
        self.choose(west.BELA, 22, 23)
        self.assertTrue(self.fire("sq_attest"))
        self.assertFalse(self.fire("sq_attest"))
        for item in (west.PASS, west.RECEIPT, west.BOOK):
            self.assertEqual(self.s.items[item], 0)
        self.assertIn("sq_spared", self.s.flags)
        self.assertNotIn("sq_listed", self.s.flags)
        self.assertEqual(self.s.items[west.PAY], 1)
        self.choose(west.LEV, 0, 26)
        self.assertIn("sq_cot", self.s.flags)
        self.check_stay()
        self.assertNotIn(26, [o.next for o in self.replies(west.LEV, 0)])

    def test_found_on_walk_and_reported(self):
        self.s.map = west.SQUARE
        self.s.items[west.BOOK] = 1
        book = next(r for r in self.p.maps[west.SQUARE].refs if r.name == "sq_mail_book")
        self.assertTrue(logic.eval_conds(book.conditions, self.s))
        self.assertTrue(self.fire("sq_pickup"))
        self.assertFalse(logic.eval_conds(book.conditions, self.s))
        self.assertTrue(self.fire("sq_request"))
        self.choose(west.BELA, 0, 20)
        self.choose(west.BELA, 20, 21)
        self.choose(west.BELA, 21, 26)
        self.assertEqual(self.s.items[west.BOOK], 1)
        self.assertNotIn(west.PAY, self.s.items)
        self.choose(west.BELA, 0, 20)
        self.choose(west.BELA, 20, 21)
        self.choose(west.BELA, 21, 25)
        self.assertIn("sq_listed", self.s.flags)
        self.assertNotIn("sq_spared", self.s.flags)
        self.assertEqual(self.s.items[west.PAY], 1)
        self.assertEqual(self.s.items[west.BOOK], 0)
        self.assertNotIn(20, [o.next for o in self.replies(west.BELA, 0)])
        self.assertNotIn(25, [o.next for o in self.replies(west.BELA, 21)])
        self.choose(west.LEV, 0, 25)
        self.assertNotIn(25, [o.next for o in self.replies(west.LEV, 0)])
        self.assertNotIn("sq_cot", self.s.flags)

    def test_invitation_does_not_require_restarting_dialog(self):
        self.assertNotIn(31, [o.next for o in self.replies(west.LEV, 0)])
        for offer in (10, 26):
            self.assertIn(31, [o.next for o in self.replies(west.LEV, offer)])
        self.s.flags.add("sq_cot")
        self.assertIn(31, [o.next for o in self.replies(west.LEV, 0)])

    def test_passenger_moves_only_after_arrival(self):
        def present(cell):
            self.s.map = cell
            return [r for r in self.p.maps[cell].refs if r.npc == west.MIRA
                    and logic.eval_conds(r.conditions, self.s)]
        self.choose(west.MIRA, 0, 12)
        self.fire("ws_crossed")
        self.assertFalse(self.fire("ws_honour"))
        self.assertFalse(present(west.SQUARE))
        self.assertFalse(self.fire("sq_cross"))
        self.assertTrue(present(west.STATION))
        self.s.npc_zones.add((west.MIRA, "ws_hall"))
        self.assertTrue(self.fire("ws_honour"))
        self.assertTrue(self.fire("ws_follow"))
        self.assertFalse(present(west.SQUARE))
        self.assertFalse(self.fire("sq_pass"))
        self.s.arrivals.add((west.MIRA, west.SQUARE))
        self.assertEqual(len(present(west.SQUARE)), 1)
        self.assertTrue(self.fire("sq_pass"))
        self.assertFalse(self.fire("sq_pair"))
        self.assertFalse(self.fire("sq_cross"))
        self.assertFalse(present(west.STATION))
        self.s.npc_zones.add((west.MIRA, "sq_rail"))
        self.s.map = west.SQUARE
        self.assertTrue(self.fire("sq_cross"))
        self.assertFalse(present(west.STATION))
        self.assertEqual(len(present(west.SQUARE)), 1)
        self.choose(west.LEV, 0, 10)
        self.check_stay()
        self.assertNotIn(10, [o.next for o in self.replies(west.LEV, 0)])
        self.assertTrue(self.fire("sq_lost"))
        self.assertFalse(present(west.STATION))
        self.assertFalse(present(west.SQUARE))

    def test_fast_crossing_and_sibling_greeting(self):
        self.choose(west.MIRA, 0, 12)
        self.assertFalse(self.fire("ws_follow"))
        self.fire("ws_crossed")
        self.assertTrue(self.fire("ws_follow"))
        # The event may run again after going back for her.
        self.assertTrue(self.fire("ws_follow"))
        self.s.map = west.SQUARE
        self.assertFalse(self.fire("sq_pass"))
        self.assertFalse(self.fire("sq_pair"))
        self.s.arrivals.add((west.MIRA, west.SQUARE))
        self.assertTrue(self.fire("sq_pass"))
        rep = self.s.faction_rep.get(west.RESIDENTS, 0)
        self.assertTrue(self.fire("sq_pair"))
        self.assertFalse(self.fire("sq_amend"))
        self.assertFalse(self.fire("sq_pair"))
        self.assertEqual(self.s.faction_rep[west.RESIDENTS], rep + 2)
        self.assertFalse(self.fire("sq_cross"))
        self.assertNotIn(10, [o.next for o in self.replies(west.LEV, 0)])
        self.s.npc_zones.add((west.MIRA, "sq_rail"))
        self.assertTrue(self.fire("sq_cross"))
        self.assertIn(10, [o.next for o in self.replies(west.LEV, 0)])

    def test_walk_refused_without_papers_or_after_death(self):
        self.fire("ws_crossed")
        self.assertFalse(self.fire("ws_follow"))
        self.s.flags.add("ws_amended")
        self.assertTrue(self.fire("ws_follow"))
        self.s.dead.add(west.MIRA)
        self.assertFalse(self.fire("ws_follow"))
        self.s.arrivals.add((west.MIRA, west.SQUARE))
        self.s.map = west.SQUARE
        self.assertFalse(self.fire("sq_pass"))
        self.assertFalse(self.fire("sq_amend"))

    def test_clerk_does_not_supply_miras_story(self):
        self.choose(west.WARD, 0, 10)
        self.fire("ws_crossed")
        self.fire("ws_allocation")
        self.choose(west.ZORA, 0, 12)
        self.choose(west.ZORA, 12, 13)
        self.assertNotIn("ws_sock", self.s.flags)
        self.s.map = west.SQUARE
        self.s.flags.update(("sq_arrived", "ws_sock"))  # also test old desk saves
        arrival, = (o for o in self.replies(west.LEV, 0) if o.next == 10)
        self.assertNotIn("Mira", arrival.text["english"])
        self.choose(west.LEV, 0, 10)
        self.assertEqual([o.next for o in self.replies(west.LEV, 10)], [31, -1])
        self.assertNotIn("ticket", self.replies(west.LEV, 10)[-1].text["english"])
        self.assertIn("sq_cot", self.s.flags)

    def test_meet_at_rail_after_surrendering_duplicate(self):
        self.s.map = west.SQUARE
        self.s.flags.update(("sq_arrived", "ws_amended", "ws_tally_filed", "ws_sock"))
        def arrived():
            reply, = [o for o in self.replies(west.LEV, 0) if o.next == 10]
            return reply.text["english"]
        self.assertNotIn("Mira", arrived())  # the rumour or the sheet alone is insufficient
        logic.run_actions(self.npcs[west.MIRA].node(20).actions, self.s, self.p, west.MIRA)
        self.assertIn("Mira", arrived())  # access even when the old spoken set is missing
        self.s.talked.add(west.MIRA)
        self.assertIn("Mira", arrived())
        self.choose(west.LEV, 0, 10)
        self.assertNotIn("ws_compared", self.s.flags)
        self.assertNotIn("ticket", self.replies(west.LEV, 10)[-1].text["english"])
        self.assertNotIn(10, [o.next for o in self.replies(west.LEV, 0)])

    def test_mira_in_hall_shares_name_but_not_sock_or_ticket(self):
        self.s.map = west.SQUARE
        self.s.talked.add(west.MIRA)
        self.assertNotIn(10, [o.next for o in self.replies(west.LEV, 0)])
        self.s.flags.add("sq_arrived")
        option, = [o for o in self.replies(west.LEV, 0) if o.next == 10]
        self.assertIn("Mira", option.text["english"])
        self.choose(west.LEV, 0, 10)
        self.assertEqual([o.next for o in self.replies(west.LEV, 10)], [31, -1])
        self.assertNotIn("ticket", self.replies(west.LEV, 10)[-1].text["english"])

    def test_mira_is_the_source_not_her_brother_or_the_handover(self):
        self.talk(west.MIRA)
        self.choose(west.MIRA, 0, 12)
        self.s.map = west.SQUARE
        self.choose(west.LEV, 0, 13)
        self.choose(west.LEV, 13, 12)
        self.assertIn("ws_sock", self.s.flags)
        self.assertNotIn(14, [o.next for o in self.replies(west.LEV, 10)])
        self.s.flags.add("sq_arrived")
        logic.run_actions(self.npcs[west.MIRA].node(20).actions, self.s, self.p, west.MIRA)
        self.choose(west.LEV, 0, 10)
        self.choose(west.LEV, 10, 14)

    def test_follow_up_after_bad_news_once(self):
        self.talk(west.MIRA)
        self.choose(west.MIRA, 0, 11)
        self.s.map = west.SQUARE
        self.s.flags.add("ws_mira_held")
        self.choose(west.LEV, 0, 11)
        self.assertNotIn(11, [o.next for o in self.replies(west.LEV, 0)])
        self.s.flags.update(("ws_amended", "sq_told"))  # pre-fix bad news save
        self.assertNotIn(10, [o.next for o in self.replies(west.LEV, 0)])
        self.s.flags.add("sq_arrived")
        self.s.flags.add("sq_lost")
        self.assertNotIn(10, [o.next for o in self.replies(west.LEV, 0)])
        self.s.flags.remove("sq_lost")
        self.choose(west.LEV, 0, 10)
        self.choose(west.LEV, 10, 14)
        self.assertNotIn(10, [o.next for o in self.replies(west.LEV, 0)])

    def test_corrected_papers_on_the_street(self):
        self.s.flags.update(("ws_through", "ws_amended", "ws_reported", "ws_mira_held"))
        self.assertTrue(self.fire("ws_follow"))
        self.s.map = west.SQUARE
        self.s.arrivals.add((west.MIRA, west.SQUARE))
        self.assertTrue(self.fire("sq_pass"))
        self.assertTrue(self.fire("sq_amend"))
        self.assertEqual(self.s.faction_rep[west.RESIDENTS], 3)
        self.assertEqual(self.s.rep, 0)
        self.s.map = west.STATION
        self.s.npc_zones.add((west.MIRA, "ws_hall"))
        self.assertFalse(self.fire("ws_recall"))
        self.assertFalse(self.fire("ws_follow"))

    def test_reject_invalid_departures(self):
        event = self.events["ws_follow"]
        original = event.actions[0]
        for change in (dict(value=0), dict(target="no_such_actor"), dict(delay=1), dict(target=west.BELA)):
            event.actions[0] = dict(original, **change)
            self.assertTrue(any(i.severity == "error" for i in validate.validate(self.p, check_files=False)))

    def test_rescue_pipe_lies_flat_on_bench_at_spawn(self):
        pipe, = (r for r in self.p.maps[west.CHEMIST].refs if r.name == "rx_pipe")
        self.assertEqual((pipe.id, pipe.type, pipe.classname), (22, "item", "weapon_rpm_pipe"))
        # w_pipe.mdl runs along local Z. Leave room for its 19-unit long end
        # and 6.5-unit grip all the way down the workbench in chemist.py.
        pitch, yaw, roll = np.radians(pipe.angles)
        axis = np.array([np.cos(roll)*np.sin(pitch)*np.cos(yaw) + np.sin(roll)*np.sin(yaw),
                         np.cos(roll)*np.sin(pitch)*np.sin(yaw) - np.sin(roll)*np.cos(yaw),
                         np.cos(roll)*np.cos(pitch)])
        self.assertLess(abs(axis[2]), .05)
        self.assertTrue(39 <= pipe.pos[2] <= 41)
        for end in (-19, 14):
            x, y, _ = pipe.pos + axis * end
            self.assertTrue(234 + 6.5 < x < 270 - 6.5 and 202 + 6.5 < y < 291 - 6.5)

    def test_battery_does_not_expose_the_shop(self):
        self.s.map = west.CHEMIST
        self.assertNotIn(20, [o.next for o in self.replies(west.BARTA, 0)])
        self.assertEqual(self.events["rx_cell"].on, "signal")
        self.assertTrue(self.fire("rx_cell"))
        self.assertFalse(self.fire("rx_cell"))
        self.assertTrue(self.fire("rx_job"))
        self.assertTrue(self.fire("rx_back_up"))
        self.assertFalse(self.fire("rx_manual_up"))
        self.assertFalse(self.fire("rx_safe"))
        self.assertFalse(self.fire("rx_repair"))
        self.assertTrue({"rx_free", "rx_power"} <= self.s.flags)
        self.assertFalse({"rx_clear", "rx_loose", "rx_unlocked"} & self.s.flags)
        self.choose(west.BARTA, 0, 20)
        self.assertNotIn(22, [o.next for o in self.replies(west.BARTA, 20)])
        self.choose(west.BARTA, 20, 21)
        self.assertEqual(self.s.items["item_healthkit"], 1)
        self.assertNotIn(20, [o.next for o in self.replies(west.BARTA, 0)])
        self.assertTrue(self.fire("rx_no_case"))

    def test_bridge_keeps_the_battery_on_the_bench(self):
        self.s.map = west.CHEMIST
        self.s.skills["repair"] = 34
        self.assertFalse(self.fire("rx_repair"))
        self.assertTrue(self.fire("rx_empty"))
        self.s.skills["repair"] = 35
        self.assertTrue(self.fire("rx_repair"))
        self.assertFalse(self.fire("rx_cell"))
        self.assertFalse(self.fire("rx_back_up"))
        self.assertTrue(self.fire("rx_manual_up"))
        self.assertTrue(self.fire("rx_manual_up"))
        self.assertEqual(self.events["rx_manual_up"].actions[0]["target"], "rx_manual")
        self.assertFalse(self.fire("rx_empty"))

    def test_glass_drawer_follows_the_clinic_and_takes_one(self):
        vial = self.p.item("item_healthvial")
        self.assertEqual(vial.return_item, west.GLASS)
        self.assertTrue(self.p.item(west.GLASS).stackable)
        self.assertLess(vial.value, 6)
        self.s.map = west.SQUARE
        self.s.items[west.GLASS] = 2
        self.assertTrue(self.fire("rx_slot_shut"))
        self.assertFalse(self.fire("rx_refund"))
        self.s.flags.add("rx_clinic")
        self.assertFalse(self.fire("rx_slot_shut"))
        self.assertTrue(self.fire("rx_take_glass"))
        self.assertFalse(self.fire("rx_slot_price"))
        self.assertTrue(self.fire("rx_refund"))
        self.assertEqual(self.s.items[west.GLASS], 1)
        self.assertEqual(self.s.items["rpm_credits"], 1)
        for lost in ("rx_dead", "rx_seized"):
            self.s.flags.add(lost)
            self.assertTrue(self.fire("rx_slot_shut"))
            self.assertFalse(self.fire("rx_take_glass"))
            self.assertFalse(self.fire("rx_refund"))
            self.s.flags.remove(lost)
        self.assertTrue(self.fire("rx_refund"))
        self.assertFalse(self.fire("rx_refund"))
        self.assertTrue(self.fire("rx_slot_price"))
        self.assertEqual(self.s.items["rpm_credits"], 2)

    def test_shop_can_be_cleared_first(self):
        self.s.map = west.CHEMIST
        self.assertFalse(self.fire("rx_risk"))
        self.assertTrue(self.fire("rx_risk", confirmed=True))
        self.assertTrue(self.fire("rx_crab_out"))
        self.assertNotIn("rx_free", self.s.flags)
        self.assertTrue(self.fire("rx_fight"))
        self.assertFalse(self.fire("rx_crab_out"))
        self.assertFalse(self.fire("rx_fight"))
        self.assertTrue(self.fire("rx_safe"))
        self.assertTrue(self.fire("rx_job"))
        self.assertNotIn("rx_power", self.s.flags)
        self.choose(west.BARTA, 0, 20)
        self.choose(west.BARTA, 20, 22)
        self.assertTrue(self.fire("rx_sign"))
        self.assertFalse(self.fire("rx_no_case"))
        self.s.items["rpm_credits"] = 6
        self.choose(west.BARTA, 0, 30)
        self.choose(west.BARTA, 30, 31)
        self.assertEqual(self.s.items["rpm_credits"], 0)
        self.assertEqual(self.s.items["item_healthvial"], 1)
        self.assertNotIn(31, [o.next for o in self.replies(west.BARTA, 30)])
        self.s.flags.add("sq_listed")
        self.assertTrue(self.fire("rx_search"))
        self.assertFalse(self.fire("rx_sign"))
        self.assertTrue(self.fire("rx_receipt"))
        self.assertFalse({20, 25, 30} & {o.next for o in self.replies(west.BARTA, 0)})

    def test_early_warning_preserves_the_case_and_window_two(self):
        self.s.map = west.CHEMIST
        self.s.flags.update(("sq_listed", "sq_alarm"))
        self.assertFalse(self.fire("rx_search"))
        self.assertTrue(self.fire("rx_hide"))
        self.assertTrue(self.fire("rx_cell"))
        self.choose(west.BARTA, 0, 20)
        self.s.skills["medicine"] = 34
        self.assertNotIn(24, [o.next for o in self.replies(west.BARTA, 20)])
        self.s.skills["medicine"] = 35
        self.choose(west.BARTA, 20, 24)
        self.assertEqual(self.s.items["item_healthvial"], 1)
        self.assertNotIn("item_healthkit", self.s.items)
        self.s.map = west.STATION
        self.assertNotIn(22, [o.next for o in self.replies(west.ZORA, 0)])
        self.choose(west.ZORA, 0, 33)
        self.assertNotIn(33, [o.next for o in self.replies(west.ZORA, 0)])

    def test_zora_never_accepts_help_twice(self):
        self.s.map = west.STATION
        self.s.items["item_healthvial"] = 1
        self.choose(west.ZORA, 0, 22)
        self.assertIn("rx_hand", self.s.flags)
        self.s.map = west.CHEMIST
        self.assertTrue(self.fire("rx_fight"))
        self.s.skills["medicine"] = 40
        self.assertFalse({23, 24} & {o.next for o in self.replies(west.BARTA, 20)})

    def test_no_till_clatter_after_the_fight(self):
        self.s.map = west.CHEMIST
        def entrances(who):
            return [n.id for n in self.npcs[who].nodes
                    if n.greeting and logic.eval_conds(n.greeting, self.s, who)]
        self.assertFalse(entrances(west.LIDA))
        self.assertTrue(self.fire("rx_risk", confirmed=True))
        self.assertEqual(entrances(west.LIDA), [21])
        self.assertTrue(self.fire("rx_fight"))
        self.assertEqual(entrances(west.LIDA), [20])
        self.choose(west.BARTA, 20, 22)
        self.assertEqual(entrances(west.BARTA), [41])
        self.assertIn(30, [o.next for o in self.replies(west.BARTA, 41)])
        self.s.flags.add("sq_listed")
        self.assertTrue(self.fire("rx_search"))
        self.assertEqual(entrances(west.BARTA), [40])
        self.assertTrue(self.fire("rx_death"))
        self.assertEqual(entrances(west.LIDA), [19])

    def test_late_warning_never_restores_the_confiscated_case(self):
        self.s.map = west.CHEMIST
        self.s.flags.add("sq_listed")
        self.assertTrue(self.fire("rx_search"))
        self.s.flags.add("sq_alarm")
        self.assertFalse(self.fire("rx_hide"))
        self.assertTrue(self.fire("rx_receipt"))
        self.assertTrue(self.fire("rx_fight"))
        self.assertNotIn(20, [o.next for o in self.replies(west.BARTA, 0)])
        self.choose(west.BARTA, 0, 25)
        self.assertEqual(self.s.items["rpm_credits"], 8)
        self.assertNotIn(25, [o.next for o in self.replies(west.BARTA, 0)])

    def test_deaths_and_shortcuts_outlive_the_quest(self):
        self.s.map = west.STATION
        self.assertTrue(self.fire("rx_no_clerk"))
        self.s.map = west.CHEMIST
        self.assertTrue(self.fire("rx_cell"))
        self.s.skills["medicine"] = 50
        self.assertFalse({23, 24} & {o.next for o in self.replies(west.BARTA, 20)})
        self.assertTrue(self.fire("rx_death"))
        self.assertFalse(self.fire("rx_job"))
        self.s.map = west.SQUARE
        self.assertFalse(self.fire("rx_front"))
        self.s.map = west.CHEMIST
        self.assertTrue(self.fire("rx_exit"))
        self.s.map = west.SQUARE
        self.assertTrue(self.fire("rx_front"))
        self.assertTrue(self.fire("rx_front"))

    def queue_watch(self):
        self.choose(west.JUDIT, 0, 10)
        self.choose(west.JUDIT, 10, 11)
        self.choose(west.JUDIT, 11, 12)
        self.assertFalse(self.fire("wq_watch"))
        self.s.zone = "wq_line"
        self.assertTrue(self.fire("wq_watch"))
        self.assertFalse(self.fire("wq_find"))
        self.s.npc_zones.add((west.JUDIT, "wq_back"))
        self.assertFalse(self.fire("wq_home"))
        self.s.npc_zones.clear()

    def queue_return(self):
        self.s.npc_zones.add((west.JUDIT, "wq_phone"))
        self.assertFalse(self.fire("wq_take"))
        self.s.post_seconds[west.JUDIT] = .3
        self.assertTrue(self.fire("wq_take"))
        self.assertFalse(self.fire("wq_home"))
        self.s.npc_zones.clear()
        self.s.npc_zones.add((west.JUDIT, "wq_back"))
        self.assertTrue(self.fire("wq_home"))

    def test_viktor_withdraws_offer_even_in_mid_conversation(self):
        self.queue_watch()
        for page in (10, 11, 12):
            self.assertNotIn(19, [o.next for o in self.replies(west.VIKTOR, page)])
        self.choose(west.VIKTOR, 10, 11)
        self.queue_return()
        for page in (10, 11, 12):
            choices = [o.next for o in self.replies(west.VIKTOR, page)]
            self.assertFalse(set(choices) & {11, 14, 15})
            self.assertIn(-1, choices)
            if page != 12:
                self.assertIn(19, choices)
        self.choose(west.VIKTOR, 11, 19)
        self.assertNotIn("wq_sold", self.s.flags)
        self.assertNotIn("wq_declined", self.s.flags)
        self.assertNotIn("wq_done", self.s.flags)

    def test_watch_both_legs_then_keep_place(self):
        self.queue_watch()
        self.assertFalse(self.fire("wq_left"))
        self.assertNotIn(17, [o.next for o in self.replies(west.JUDIT, 21)])
        self.queue_return()
        self.assertTrue(self.fire("wq_kept"))
        self.s.zone = ""
        self.assertFalse(self.fire("wq_left"))
        self.assertNotIn(14, [o.next for o in self.replies(west.VIKTOR, 11)])
        self.choose(west.JUDIT, 21, 17)
        self.assertNotIn(17, [o.next for o in self.replies(west.JUDIT, 21)])
        self.assertIn("ws_relief", self.s.flags)
        self.assertEqual(self.s.items[west.CALL_SLIP], 1)
        self.assertTrue(self.fire("wq_gate"))
        self.assertTrue(self.fire("wq_gate"))
        self.assertEqual(self.s.items[west.CALL_SLIP], 1)

    def test_luggage_after_reload_and_early_departure(self):
        import shift_case
        self.assertFalse(self.fire("wq_papers"))
        self.choose(west.JUDIT,0,11)
        self.choose(west.JUDIT,11,13)
        for key,seq in (("wq_find","fetch"), ("wq_take","fetch"),
                        ("wq_empty","check"), ("wq_spent","check")):
            run = self.events[key].actions
            self.assertIn(west.fire("ws_left_case","SetAnimation",seq),run)
            self.assertIn(west.fire("wq_bag","AddOutput","spawnflags 1"),run)
            self.assertIn(west.fire("wq_bag","AddOutput","spawnflags 1025",delay=shift_case.RESET),run)
            self.assertIn(west.action("flag",name="wq_open",value=0,delay=shift_case.RESET),run)
        for key in ("wq_put_away","wq_ready"):
            self.assertIn(west.fire("wq_bag","AddOutput","spawnflags 1025"),self.events[key].actions)
        self.assertTrue(self.fire("wq_find"))
        self.s.flags.add("wq_open")
        self.assertFalse(self.fire("wq_empty"))
        self.assertTrue(self.fire("wq_put_away"))
        for _ in range(2):
            self.assertTrue(self.fire("wq_papers"))
            self.assertFalse(self.fire("wq_find"))
            self.assertTrue(self.fire("wq_empty"))
        self.assertEqual(self.s.items[west.SHIFT_CARD],1)
        self.assertEqual(self.events["wq_papers"].actions,
                         [west.fire("ws_left_case","SetBodyGroup","0")])

    def test_the_returning_owner_leaves_an_empty_case(self):
        self.queue_watch()
        self.assertFalse(self.fire("wq_papers"))
        self.queue_return()
        self.assertTrue(self.fire("wq_papers"))
        self.assertTrue(self.fire("wq_spent"))
        self.assertFalse(self.fire("wq_find"))
        self.assertFalse(self.s.items.get(west.SHIFT_CARD,0))

    def test_fetch_the_card_without_taking_her_place(self):
        self.assertTrue(self.fire("wq_closed"))
        self.assertFalse(self.fire("wq_find"))
        self.choose(west.JUDIT, 0, 11)
        self.choose(west.JUDIT, 11, 13)
        self.assertFalse(self.fire("wq_empty"))
        self.assertTrue(self.fire("wq_find"))
        self.assertTrue(self.fire("wq_empty"))
        self.assertFalse(self.fire("wq_find"))
        self.assertEqual(self.s.items[west.SHIFT_CARD], 1)
        self.choose(west.JUDIT, 20, 14)
        self.assertEqual(self.s.items[west.SHIFT_CARD], 0)
        self.assertEqual(self.s.items[west.CALL_SLIP], 1)
        self.assertNotIn(14, [o.next for o in self.replies(west.JUDIT, 20)])
        self.assertNotIn(12, [o.next for o in self.replies(west.JUDIT, 11)])
        self.assertNotIn("wq_go", self.s.flags)

    def test_sell_a_place_once_even_if_dialog_reopens(self):
        self.queue_watch()
        amount = self.s.items.get("rpm_credits", 0)
        self.choose(west.VIKTOR, 10, 11)
        self.choose(west.VIKTOR, 11, 14)
        self.assertEqual(self.s.items["rpm_credits"], amount + 6)
        self.assertNotIn(14, [o.next for o in self.replies(west.VIKTOR, 11)])
        self.queue_return()
        self.assertFalse(self.fire("wq_kept"))
        self.assertNotIn(17, [o.next for o in self.replies(west.JUDIT, 21)])
        self.assertFalse(self.fire("wq_gate"))
        self.assertIn("wq_sold", self.s.flags)
        self.assertNotIn("ws_relief", self.s.flags)

    def test_walk_off_does_not_cash_viktors_offer(self):
        self.queue_watch()
        self.s.zone = "ws_hall"
        self.assertTrue(self.fire("wq_left"))
        self.assertFalse(self.fire("wq_gone"))
        self.assertIn("wq_lost", self.s.flags)
        self.assertNotIn("wq_sold", self.s.flags)
        self.queue_return()
        self.assertFalse(self.fire("wq_kept"))

    def test_level_transfer_during_watch(self):
        self.queue_watch()
        self.assertTrue(self.fire("wq_gone"))
        self.assertNotIn(14, [o.next for o in self.replies(west.VIKTOR, 11)])
        self.assertIn("wq_done", self.s.flags)

    def test_train_time_and_duration_come_from_the_boarding_link(self):
        for key, dest in (("works", "Gasworks"), ("west", "West Station")):
            e = self.events["gw_ride_"+key]
            self.assertEqual((e.on, e.once, e.target), ("confirm_use", False, "gw_step"))
            self.assertEqual(e.prompt["english"], dest)
            self.assertEqual(e.actions, [west.fire("rpm_d_ride_"+key+"_travel", "BoardService")])

    def test_train_boarding_needs_both_a_roll_and_confirmation(self):
        self.assertTrue(self.fire("gw_check"))
        self.assertFalse(self.fire("gw_ride_works", True))
        self.assertFalse(self.fire("gw_ride_west", True))
        self.assertFalse(self.fire("gw_book", True))
        self.assertFalse(self.fire("gw_pass"))
        self.s.flags.add("ws_relief")
        self.assertTrue(self.fire("gw_pass"))
        self.assertFalse(self.fire("gw_check"))
        self.assertFalse(self.fire("gw_ride_works"))
        self.assertTrue(self.fire("gw_ride_works", True))
        self.s.map = west.INDUSTRIAL
        self.assertFalse(self.fire("gw_ride_works", True))
        self.assertFalse(self.fire("gw_ride_west", True))
        self.assertTrue(self.fire("gw_west"))
        self.assertTrue(self.fire("gw_ride_west", True))
        self.s.map = west.STATION
        self.assertTrue(self.fire("gw_ride_works", True))
        self.assertTrue("gw_arrived" in self.s.flags)

    def test_direct_arrival_always_has_a_return(self):
        self.s.dead.update((west.ANDOR, west.JUDIT, west.NELLI))
        self.s.map = west.INDUSTRIAL
        for _ in range(2):
            self.assertTrue(self.fire("gw_west"))
            self.assertFalse(self.fire("gw_ride_west"))
            self.assertTrue(self.fire("gw_ride_west", True))

    def test_unattended_book_can_be_used_only_once(self):
        self.assertTrue(self.fire("gw_no_man"))
        self.assertFalse(self.fire("gw_check"))
        self.assertFalse(self.fire("gw_book"))
        self.assertTrue(self.fire("gw_book", True))
        self.assertFalse(self.fire("gw_book", True))
        self.assertTrue(self.fire("gw_ride_works", True))

    def test_double_shift_does_not_prevent_boot_job(self):
        self.s.skills["speech"] = 29
        self.assertNotIn(13, [o.next for o in self.replies(west.ANDOR, 0)])
        self.s.skills["speech"] = 30
        self.choose(west.ANDOR, 0, 13)
        self.assertTrue(self.fire("gw_ride_works", True))
        self.assertNotIn(13, [o.next for o in self.replies(west.ANDOR, 0)])
        self.choose(west.ANDOR, 15, 10)
        self.choose(west.ANDOR, 10, 12)
        self.assertEqual(self.s.items[west.BOOTS], 1)
        self.assertNotIn(12, [o.next for o in self.replies(west.ANDOR, 10)])

    def go_to_counter(self):
        self.choose(west.ANDOR, 0, 10)
        self.choose(west.ANDOR, 10, 14)
        self.choose(west.ANDOR, 14, 12)
        self.assertTrue(self.fire("gw_ride_works", True))
        self.assertNotIn(west.CALL_SLIP, self.s.items)
        self.s.map = west.INDUSTRIAL
        self.assertTrue(self.fire("gw_west"))
        self.assertTrue(self.fire("gw_shut"))
        self.assertFalse(self.fire("gw_outside"))
        self.s.map = west.WASH
        self.assertFalse(self.fire("gw_old"))
        self.choose(west.NELLI, 10, 11)
        self.choose(west.NELLI, 11, 12)
        self.assertEqual(self.nelli_greetings(), [12])

    def report_at_station(self, reply, pay):
        self.assertEqual(self.s.items.get(west.BOOTS, 0), 0)
        self.assertNotIn(13, [o.next for o in self.replies(west.NELLI, 12)])
        self.assertFalse(self.fire("gw_old"))
        self.s.map = west.INDUSTRIAL
        self.assertTrue(self.fire("gw_ride_west", True))
        self.s.map = west.STATION
        before = self.s.items.get("rpm_credits", 0)
        self.choose(west.ANDOR, 17, reply)
        self.assertEqual(self.s.items.get("rpm_credits", 0), before + pay)
        self.assertEqual(self.s.items.get(west.PAIR, 0), 0)
        self.assertIn("gw_paid", self.s.flags)
        self.assertEqual([o.next for o in self.replies(west.ANDOR, 17)], [-1])

    def test_recall_the_right_boot(self):
        self.go_to_counter()
        self.choose(west.NELLI, 12, 13)
        self.assertEqual(self.s.items[west.PAIR], 1)
        self.assertFalse(self.fire("gw_inside"))
        self.report_at_station(18, 9)

    def test_railway_takes_the_loss(self):
        self.go_to_counter()
        self.choose(west.NELLI, 12, 14)
        self.assertNotIn(west.PAIR, self.s.items)
        self.assertFalse(self.fire("gw_inside"))
        self.report_at_station(19, 0)

    def spare_boot(self):
        self.go_to_counter()
        self.choose(west.NELLI, 12, 15)
        self.assertFalse(self.fire("gw_last"))
        self.assertTrue(self.fire("gw_old"))
        self.assertFalse(self.fire("gw_old"))
        self.assertTrue(self.fire("gw_dry"))
        self.assertIn(west.fire("gw_rail", "Kill"), self.events["gw_old"].actions)
        self.assertIn(west.fire("gw_rail", "Kill"), self.events["gw_dry"].actions)
        self.assertEqual(self.nelli_greetings(), [16])

    def nelli_greetings(self):
        return [n.id for n in self.npcs[west.NELLI].nodes
                if n.greeting and logic.eval_conds(n.greeting, self.s)]

    def test_can_reconsider_after_finding_the_spare(self):
        self.spare_boot()
        self.assertFalse(self.fire("gw_stowed"))
        self.assertFalse(self.fire("gw_idle_last"))
        self.choose(west.NELLI, 16, 13)
        self.assertTrue(self.fire("gw_idle_last"))
        self.assertEqual(self.nelli_greetings(), [13])
        self.report_at_station(18, 9)

    def test_can_leave_the_counter_after_fixing_the_boot(self):
        self.spare_boot()
        self.assertTrue(self.fire("gw_last"))
        self.assertTrue(self.fire("gw_stowed"))
        self.assertFalse(self.fire("gw_idle_last"))
        self.assertEqual(self.nelli_greetings(), [16])
        self.assertEqual([o.next for o in self.replies(west.NELLI, 16)], [17, 13, 14, -1])
        self.choose(west.NELLI, 16, 14)
        self.assertEqual(self.nelli_greetings(), [14])
        self.report_at_station(19, 0)

    def test_mend_at_the_cobblers_last(self):
        self.s.skills["repair"] = 34
        self.s.map = west.WASH
        self.assertTrue(self.fire("gw_no_last"))
        self.assertFalse(self.fire("gw_last"))
        self.s.map = west.STATION
        self.s.flags.add("ws_relief")
        self.assertTrue(self.fire("gw_pass"))
        self.spare_boot()
        self.assertNotIn(17, [o.next for o in self.replies(west.NELLI, 16)])
        self.assertTrue(self.fire("gw_last"))
        self.assertFalse(self.fire("gw_last"))
        self.choose(west.NELLI, 16, 17)
        self.assertTrue(self.fire("gw_inside"))
        self.s.map = west.INDUSTRIAL
        self.assertTrue(self.fire("gw_outside"))
        self.assertFalse(self.fire("gw_shut"))
        self.report_at_station(20, 12)

    def test_skilled_player_can_set_the_heel_plate_at_the_counter(self):
        self.s.skills["repair"] = 35
        self.spare_boot()
        self.choose(west.NELLI, 16, 17)
        self.assertFalse(self.fire("gw_last"))
        self.assertNotIn("gw_mended", self.s.flags)
        self.report_at_station(20, 12)

    def touch_scale(self, target):
        self.s.map = west.INDUSTRIAL
        # RPMLogic::NoteUse dispatches matching regular events in
        # declaration order before asking about the first confirmation.
        return [e.id for e in self.p.events if e.target == target and
                e.on == "use" and self.fire(e.id)]

    def greeting_ids(self, who):
        return [n.id for n in self.npcs[who].nodes
                if n.greeting and logic.eval_conds(n.greeting, self.s, who)]

    def ledger_result(self, method, meal):
        self.assertIn("sw_done", self.s.flags)
        self.assertEqual({k for k in ("sw_fixed", "sw_sealed", "sw_piped") if k in self.s.flags},
                         {"sw_"+method})
        for key in ("sw_return", "sw_stamp", "sw_correct", "sw_self", "sw_there"):
            self.assertFalse(self.fire(key, True), key)
        before = self.s.items.copy()
        for _ in range(2):
            self.assertTrue(self.fire("sw_restore_"+method))
            self.assertEqual(self.s.items, before)
            self.assertEqual(self.touch_scale("gw_tare"), [])
            self.assertEqual(self.touch_scale("sw_board"), [])
        self.s.map = west.LANDING
        self.choose(west.HANA, 0, meal)
        self.assertFalse({30, 31, 32} & {x.next for x in self.replies(west.HANA, 0)})
        self.assertEqual(self.s.items.get(west.SOUP, 0), before.get(west.SOUP, 0) + (meal != 31))

    def test_bridge_starts_only_once_and_wages_survive_the_return(self):
        self.assertEqual(self.touch_scale("gw_tare"), ["sw_new_head"])
        self.assertEqual(self.touch_scale("gw_tare"), ["sw_empty"])
        self.assertEqual(self.greeting_ids(west.SAVA), [20])
        self.assertFalse(self.fire("sw_correct", True))
        self.assertEqual(self.touch_scale("sw_board"), ["sw_copy"])
        self.assertEqual(self.touch_scale("sw_board"), ["sw_already"])
        self.assertEqual(self.s.items[west.TICKET], 1)
        self.assertFalse(self.fire("sw_correct"))
        self.assertTrue(self.fire("sw_correct", True))
        self.assertEqual(self.greeting_ids(west.DENI), [19])
        self.assertEqual(self.greeting_ids(west.SAVA), [15])
        before = self.s.items.get("rpm_credits", 0)
        self.choose(west.SAVA, 15, 17)
        self.assertEqual(self.s.items["rpm_credits"], before+12)
        self.assertNotIn(17, [o.next for o in self.replies(west.SAVA, 15)])
        self.assertEqual(self.greeting_ids(west.SAVA), [19])
        self.ledger_result("fixed", 31)

    def test_both_workmen_can_be_absent(self):
        self.s.dead.update((west.SAVA, west.DENI))
        self.assertEqual(self.touch_scale("sw_reader"), ["sw_gate"])
        self.assertEqual(self.touch_scale("sw_board"), ["sw_new_bill"])
        self.assertEqual(self.s.quests[west.WEIGHT], ["active", 0])
        self.assertEqual(self.touch_scale("sw_board"), ["sw_already"])
        self.assertEqual(self.s.items[west.TICKET], 1)
        self.assertFalse(self.fire("sw_stamp"))
        self.assertTrue(self.fire("sw_stamp", True))
        self.ledger_result("sealed", 30)

    def start_at_the_worker(self):
        self.s.map = west.INDUSTRIAL
        self.choose(west.SAVA, 0, 11)
        self.choose(west.SAVA, 11, 10)
        self.assertEqual(self.s.quests[west.WEIGHT], ["active", 0])
        self.assertEqual(self.touch_scale("sw_board"), ["sw_copy"])
        self.assertEqual(self.greeting_ids(west.SAVA), [21])
        self.assertEqual(self.greeting_ids(west.DENI), [10])
        self.assertFalse(self.fire("sw_return", True))
        self.assertEqual(self.touch_scale("sw_valve"), ["sw_cold"])

    def send_engineer(self):
        self.choose(west.DENI, 14, 16)
        self.choose(west.DENI, 16, 17)
        self.assertTrue(self.fire("sw_promise"))
        self.assertEqual(self.greeting_ids(west.DENI), [18])
        self.assertFalse(self.fire("sw_return"))
        self.assertTrue(self.fire("sw_return", True))
        self.assertTrue(self.fire("sw_warm"))
        self.assertFalse(self.fire("sw_there"))
        self.assertFalse(self.fire("sw_correct", True))
        self.assertFalse(self.fire("sw_stamp", True))
        self.assertEqual(self.greeting_ids(west.SAVA), [22])
        self.assertEqual(self.greeting_ids(west.DENI), [23])

    def test_the_wash_house_needs_water_and_somebody_to_vouch(self):
        self.start_at_the_worker()
        self.s.skills["speech"] = 39
        self.assertEqual([o.next for o in self.replies(west.DENI, 14)], [15, -1])
        self.s.flags.add("pw_house")
        self.assertNotIn(17, [o.next for o in self.replies(west.DENI, 16)])
        self.s.flags.add("gw_patch")
        self.send_engineer()
        self.s.npc_zones.add((west.DENI, "sw_head"))
        self.assertFalse(self.fire("sw_there"))
        self.s.post_seconds[west.DENI] = 1.2
        self.assertTrue(self.fire("sw_there"))
        self.assertEqual(self.greeting_ids(west.SAVA), [18])
        self.assertEqual(self.greeting_ids(west.DENI), [21])
        self.ledger_result("piped", 32)

    def test_can_finish_without_waiting_for_a_blocked_engineer(self):
        self.start_at_the_worker()
        self.s.skills["speech"] = 40
        self.s.flags.add("pw_house")
        self.send_engineer()
        self.s.dead.add(west.DENI)
        self.assertEqual(self.touch_scale("gw_tare"), ["sw_self"])
        self.assertEqual(self.greeting_ids(west.SAVA), [19])
        self.ledger_result("piped", 32)

    def test_loss_of_a_promised_engineer_leaves_the_other_choices(self):
        self.start_at_the_worker()
        self.s.flags.update(("pw_house", "gw_patch"))
        self.choose(west.DENI, 16, 17)
        self.s.dead.add(west.DENI)
        self.assertFalse(self.fire("sw_return", True))
        self.assertEqual(self.touch_scale("sw_valve"), ["sw_lost"])
        self.assertTrue(self.fire("sw_stamp", True))
        self.assertEqual(self.greeting_ids(west.SAVA), [16])
        self.ledger_result("sealed", 30)

    def meet_fitter(self, direct=False):
        self.s.map = west.SQUARE
        if direct:
            self.choose(rail.PALI, 0, 10)
            self.choose(rail.PALI, 10, 11)
        else:
            self.choose(rail.ILKA, 0, 10)
            self.choose(rail.ILKA, 10, 11)
            self.choose(rail.ILKA, 11, 12)
        self.assertIn("tr_open", self.s.flags)
        self.assertEqual(self.s.quests[rail.JOB][0], "active")

    def fitter_job(self):
        return next(pkg.uid for pkg in self.npcs[rail.PALI].actor.packages
                    if logic.eval_conds(pkg.conditions, self.s, rail.PALI))

    def board(self):
        for stop, package in (("kerb", "tr_cross"), ("step", "tr_board"), ("cab", "tr_check")):
            self.assertEqual(self.fitter_job(), package)
            self.s.npc_zones = {(rail.PALI, "tr_at_"+stop)}
            self.s.post_seconds[rail.PALI] = .28
            self.assertFalse(self.fire("tr_reach_"+stop))
            self.assertEqual(self.greeting_ids(rail.PALI), [12])
            self.s.post_seconds[rail.PALI] = .31
            self.assertTrue(self.fire("tr_reach_"+stop))
        self.assertEqual(self.greeting_ids(rail.PALI), [13])
        self.assertTrue(self.fire("tr_cab_here"))

    def public_window(self):
        from work_register import REGISTER
        return {e.key: e for e in self.p.terminal(REGISTER).entries if logic.eval_conds(e.conditions, self.s)}

    def use_window(self, key):
        e = self.public_window()[key]
        self.assertEqual(e.kind(), "action")
        self.assertTrue(e.once)
        logic.run_actions(e.actions, self.s, self.p)
        self.assertNotIn(key, self.public_window())

    def missing_foreman(self):
        self.s.map = west.SQUARE
        self.s.items[west.BOOK] = 1
        self.s.items[west.PASS] = 1
        self.assertTrue(self.fire("sq_pickup"))
        self.assertFalse(self.fire("sq_fallback"))
        self.assertNotIn("11", self.public_window())
        self.s.dead.add(west.BELA)
        self.assertFalse(self.fire("sq_request"))
        self.assertTrue(self.fire("sq_fallback"))
        self.assertFalse(self.fire("sq_fallback"))
        self.assertIn("9", self.public_window())
        self.assertIn("11", self.public_window())
        self.assertNotIn("10", self.public_window())

    def test_return_only_the_stamp_after_losing_the_foreman(self):
        self.missing_foreman()
        self.s.stats["int"] = 6
        self.assertTrue(self.fire("sq_split", True))
        self.assertNotIn("11", self.public_window())
        self.use_window("10")
        self.assertEqual(self.s.items[west.RECEIPT], 0)
        self.assertTrue(self.fire("sq_attest"))
        self.assertEqual(self.s.items[west.PASS], 0)
        self.assertEqual(set(self.public_window()), {"5", "12"})
        self.assertFalse(self.s.flags.intersection({"sq_paid", "sq_spared", "sq_listed"}))
        self.assertNotIn(west.PAY, self.s.items)
        self.assertEqual(self.s.faction_rep[west.PORTERS], 1)
        self.assertTrue(self.fire("ls_lead_sq_found"))
        self.assertEqual(self.s.quests[west.LOOP][0], "active")

    def test_turn_over_whole_book_without_the_foreman(self):
        self.missing_foreman()
        self.use_window("11")
        self.assertTrue({"sq_listed", "sq_filed"} <= self.s.flags)
        self.assertEqual(self.s.items[west.BOOK], 0)
        self.assertFalse(self.fire("sq_split", True))
        self.assertNotIn(west.PAY, self.s.items)
        self.assertEqual(self.s.faction_rep[west.CONTROL], 2)
        self.assertEqual(self.s.faction_rep[west.RESIDENTS], -4)
        self.assertNotIn("6", self.public_window())
        self.assertNotIn("10", self.public_window())
        self.assertTrue(self.fire("ls_lead_sq_found"))

    def test_substitute_needs_an_unused_chit_and_a_live_fitter(self):
        self.s.map = west.SQUARE
        self.assertEqual(set(self.public_window()), {"1", "5"})
        self.s.items[west.PASS] = 1
        self.assertNotIn("2", self.public_window())
        self.meet_fitter()
        for conflict in ("tr_dead", "tr_decided", "tr_broken", "sq_paid"):
            self.s.flags.add(conflict)
            self.assertNotIn("2", self.public_window())
            self.s.flags.remove(conflict)
        self.s.faction_rep[west.CONTROL] = -10
        self.assertEqual(set(self.public_window()), {"1", "5", "8"})
        self.s.faction_rep[west.CONTROL] = -9
        self.assertIn(14, [o.next for o in self.replies(west.BELA, 0)])
        self.use_window("2")
        self.assertEqual(self.s.items[west.PASS], 0)
        self.assertNotIn(14, [o.next for o in self.replies(west.BELA, 0)])
        self.assertIn(10, [o.next for o in self.replies(west.BELA, 0)])
        self.assertTrue({"tr_pass", "tr_go", "tr_reassigned", "tr_decided"} <= self.s.flags)
        self.assertEqual(set(self.public_window()), {"3", "5"})
        self.assertTrue(self.fire("tr_shunt"))
        self.assertFalse(self.fire("tr_resume"))
        self.assertFalse(self.fire("tr_photo"))
        self.board()
        self.assertFalse(self.fire("tr_shunt"))
        self.assertTrue(self.fire("tr_resume"))
        self.assertFalse(self.fire("tr_resume"))
        self.assertEqual(self.s.faction_rep[west.CONTROL], -9)

    def test_supplement_follows_a_completed_report_and_has_one_receipt(self):
        self.s.map = west.SQUARE
        self.s.flags.add("tr_report")
        self.s.faction_rep[west.CONTROL] = 1
        self.assertNotIn("6", self.public_window())
        for report in ("ls_confirm", "tr_held"):
            self.s.flags.add(report)
            self.s.faction_rep[west.CONTROL] = 0
            self.assertNotIn("6", self.public_window())
            self.s.faction_rep[west.CONTROL] = 1
            self.assertIn("6", self.public_window())
            self.s.flags.remove(report)
        self.s.flags.add("ls_confirm")
        self.use_window("6")
        self.assertEqual(self.s.items[west.STUB], 1)
        self.s.map = west.LANDING
        self.choose(west.HANA, 0, 10)
        self.choose(west.HANA, 10, 11)
        self.assertEqual(self.s.items[west.STUB], 0)
        self.assertEqual(self.s.items[west.SOUP], 1)
        self.s.map = west.SQUARE
        self.s.flags.add("tr_held")
        self.assertEqual(set(self.public_window()), {"1", "7"})

    def test_new_residents_have_persistent_identities(self):
        refs = self.p.maps[west.SQUARE].refs
        for who in (rail.ILKA, rail.PALI, rail.POST):
            self.assertTrue(self.npcs[who].actor.shared_vitals)
            self.assertEqual(sum(r.type == "npc" and r.npc == who for r in refs), 1)
        ref = next(r for r in refs if r.type == "npc" and r.npc == rail.PALI)
        self.assertTrue(logic.eval_conds(ref.conditions, self.s))
        for flag in ("tr_taken", "tr_dead"):
            self.s.flags.add(flag)
            self.assertFalse(logic.eval_conds(ref.conditions, self.s))
            self.s.flags.remove(flag)

    def test_shutter_needs_the_job_and_the_station_rail(self):
        self.s.map = west.SQUARE
        self.s.zone = "tr_north"
        self.assertFalse(self.fire("tr_photo"))
        self.meet_fitter()
        self.assertEqual(self.fitter_job(), "tr_hide")
        self.s.zone = ""
        self.assertTrue(self.fire("tr_wrong"))
        self.assertFalse(self.fire("tr_wrong"))
        self.assertFalse(self.fire("tr_photo"))
        self.assertEqual(self.fitter_job(), "tr_hide")
        self.s.zone = "tr_north"
        self.assertTrue(self.fire("tr_photo"))
        self.assertEqual(self.s.faction_rep[west.CONTROL], -1)
        self.assertFalse(self.fire("tr_photo"))
        self.assertFalse(any(o.next >= 0 for o in self.replies(rail.POST, 10)))
        self.assertTrue(self.fire("tr_damage"))
        self.assertFalse(self.fire("tr_gap"))
        self.assertFalse(self.fire("tr_resume"))
        self.assertEqual(self.greeting_ids(rail.POST), [16])
        self.assertEqual(self.fitter_job(), "tr_cross")
        self.assertFalse(self.fire("tr_reach_cab"))

    def test_rim_requires_a_lesson_in_the_cab_and_pays_once(self):
        self.s.map = west.SQUARE
        self.s.skills["repair"] = 32
        self.s.zone = "tr_platform"
        self.assertTrue(self.fire("tr_stuck"))
        self.assertFalse(self.fire("tr_pull"))
        self.assertTrue(self.fire("tr_damage"))
        self.assertFalse(self.fire("tr_gap"))
        self.meet_fitter(direct=True)
        self.assertTrue(self.fire("tr_gap"))
        self.assertTrue(self.fire("tr_out"))
        self.assertFalse(self.fire("tr_photo"))
        self.assertFalse(self.fire("tr_resume"))
        self.board()
        self.assertFalse(self.fire("tr_pull"))
        self.s.npc_zones.clear()
        self.assertEqual(self.greeting_ids(rail.PALI), [12])
        self.assertEqual([o.next for o in self.replies(rail.PALI, 13) if o.next >= 0], [])
        self.s.npc_zones.add((rail.PALI, "tr_at_cab"))
        self.choose(rail.PALI, 13, 14)
        self.assertEqual(self.fitter_job(), "tr_coach")
        self.assertEqual(self.greeting_ids(rail.PALI), [14])
        self.assertNotIn("tr_done", self.s.flags)
        self.assertEqual(self.s.skills["repair"], 32)
        self.assertFalse(self.fire("tr_reset"))
        self.s.zone = "tr_north"
        self.assertFalse(self.fire("tr_pull"))
        self.s.zone = "tr_platform"
        self.assertTrue(self.fire("tr_pull"))
        self.assertEqual(self.s.skills["repair"], 35)
        self.assertEqual(self.s.faction_rep[west.PORTERS], 1)
        self.assertIn("tr_lesson", self.s.flags)
        self.assertTrue(self.fire("tr_release_rim"))
        self.assertFalse(self.fire("tr_after_you"))
        self.s.zone = "tr_front"
        self.assertFalse(self.fire("tr_after_you"))
        self.assertEqual(self.fitter_job(), "tr_coach")
        self.s.zone = ""
        self.assertTrue(self.fire("tr_after_you"))
        self.s.zone = "tr_front"
        self.assertEqual(self.fitter_job(), "tr_shop")
        self.assertTrue(self.fire("tr_put_away"))
        self.assertEqual(self.greeting_ids(rail.ILKA), [16])
        self.assertEqual(self.greeting_ids(rail.PALI), [17])
        for _ in range(2):
            self.assertTrue(self.fire("tr_reset"))
            self.assertFalse(self.fire("tr_pull"))
            self.assertEqual(self.s.skills["repair"], 35)
        self.assertEqual([a["target"] for a in self.events["tr_reset"].actions], ["tr_spindle"])

    def test_pass_uses_faction_standing_and_ends_at_the_kerb(self):
        self.meet_fitter()
        self.s.rep = 55
        self.s.skills["speech"] = 29
        self.s.faction_rep[west.PORTERS] = 2
        self.assertNotIn(11, [o.next for o in self.replies(rail.POST, 10)])
        self.s.faction_rep[west.PORTERS] = 3
        self.choose(rail.POST, 10, 11)
        self.assertTrue(self.fire("tr_shunt"))
        self.assertFalse(self.fire("tr_resume"))
        self.assertEqual(self.greeting_ids(rail.POST), [11])
        self.s.zone = "tr_north"
        self.assertFalse(self.fire("tr_photo"))
        before = self.s.items.get("rpm_credits", 0)
        self.board()
        self.assertTrue(self.fire("tr_resume"))
        self.assertFalse(self.fire("tr_shunt"))
        self.assertEqual(self.greeting_ids(rail.POST), [17])
        self.choose(rail.PALI, 13, 15)
        self.assertNotIn(15, [o.next for o in self.replies(rail.PALI, 13)])
        self.assertEqual(self.s.items["rpm_credits"], before+6)
        self.assertFalse(self.fire("tr_pull"))
        self.assertIn("tr_paid", self.s.flags)
        self.s.zone = "tr_front"
        self.assertEqual(self.fitter_job(), "tr_check")
        self.assertFalse(self.fire("tr_after_you"))
        self.s.zone = ""
        self.assertTrue(self.fire("tr_after_you"))
        self.assertEqual(self.fitter_job(), "tr_shop")
        self.assertTrue(self.fire("tr_release_rim"))

    def test_speech_permit_lapses_if_fitter_dies_before_crossing(self):
        self.meet_fitter()
        self.s.skills["speech"] = 30
        self.choose(rail.POST, 10, 11)
        self.s.dead.add(rail.PALI)
        self.assertTrue(self.fire("tr_dead"))
        self.assertTrue(self.fire("tr_resume"))
        self.assertFalse(self.fire("tr_shunt"))
        self.assertFalse(self.fire("tr_reach_kerb"))
        self.assertEqual(self.greeting_ids(rail.ILKA), [19])

    def report_fitter(self):
        self.meet_fitter()
        self.choose(rail.POST, 10, 12)
        self.assertNotIn("tr_report", self.s.flags)
        self.choose(rail.POST, 12, 14)
        self.assertNotIn("tr_report", self.s.flags)
        self.choose(rail.POST, 10, 12)
        self.choose(rail.POST, 12, 13)
        self.assertEqual(self.fitter_job(), "tr_dock")
        self.assertEqual(self.greeting_ids(rail.POST), [13])
        self.assertFalse(self.fire("tr_booked"))
        self.assertFalse(self.fire("tr_escape"))
        self.assertFalse(self.fire("tr_house"))
        self.assertNotIn("tr_done", self.s.flags)
        self.s.npc_zones.add((rail.PALI, "tr_detain"))
        self.s.post_seconds[rail.PALI] = .6

    def test_arrest_requires_two_survivors_and_removes_only_on_departure(self):
        self.report_fitter()
        before = self.s.items.get("rpm_credits", 0)
        self.assertTrue(self.fire("tr_booked"))
        self.assertEqual(self.s.items["rpm_credits"], before+8)
        self.assertEqual(self.s.faction_rep[west.CONTROL], 2)
        self.assertEqual(self.s.faction_rep[west.PORTERS], -2)
        self.assertEqual(self.s.faction_rep[west.RESIDENTS], -2)
        self.assertEqual(self.greeting_ids(rail.ILKA), [17])
        self.assertEqual(self.greeting_ids(rail.POST), [15])
        ref, = (r for r in self.p.maps[west.SQUARE].refs if r.npc == rail.PALI)
        self.assertTrue(logic.eval_conds(ref.conditions, self.s))
        self.assertTrue(self.fire("tr_house"))
        self.assertFalse(logic.eval_conds(ref.conditions, self.s))
        self.assertFalse(self.fire("tr_booked"))
        self.assertEqual(self.s.items["rpm_credits"], before+8)
        self.assertFalse(self.fire("tr_escape"))

    def test_lost_officer_cannot_pay_bounty(self):
        self.report_fitter()
        before = self.s.items.copy()
        self.s.dead.add(rail.POST)
        self.assertFalse(self.fire("tr_booked"))
        self.assertTrue(self.fire("tr_escape"))
        self.assertFalse(self.fire("tr_house"))
        self.assertEqual(self.s.items, before)
        self.assertEqual(self.fitter_job(), "tr_leave")
        self.assertEqual(self.greeting_ids(rail.ILKA), [18])
        self.assertEqual(self.greeting_ids(rail.PALI), [19])

    def test_no_bounty_for_a_dead_man(self):
        self.report_fitter()
        self.s.dead.add(rail.PALI)
        self.assertTrue(self.fire("tr_dead"))
        self.assertFalse(self.fire("tr_booked"))
        self.assertFalse(self.fire("tr_escape"))
        self.assertFalse(self.fire("tr_house"))
        self.assertEqual(self.greeting_ids(rail.ILKA), [19])
        self.assertNotIn("tr_done", self.s.flags)

    def test_declining_the_fee_is_exclusive_with_both_other_rewards(self):
        self.meet_fitter()
        self.s.zone = "tr_north"
        self.assertTrue(self.fire("tr_photo"))
        self.board()
        before = self.s.items.copy()
        self.choose(rail.PALI, 13, 16)
        self.assertEqual(self.s.items, before)
        self.assertEqual(self.s.faction_rep[west.RESIDENTS], 2)
        self.assertEqual(self.s.faction_rep[west.PORTERS], 1)
        self.assertTrue({"tr_done", "tr_gift"} <= self.s.flags)
        self.assertEqual([o.next for o in self.replies(rail.PALI, 13) if o.next >= 0], [])
        self.assertFalse(self.fire("tr_pull"))

    def test_ck_validation(self):
        errors = [i.message for i in validate.validate(self.p, check_files=False) if i.severity == "error"]
        self.assertEqual(errors, [])
        self.assertEqual(len(self.p.events), len(self.events))
        self.assertEqual(len(self.p.npcs), len(self.npcs))

    def test_notices_leave_room_for_speech(self):
        from cast import RATE, notice_sounds
        notices = notice_sounds()
        self.assertEqual(set(notices), {"area_discovered", "quest_started",
                                        "quest_completed_or_good_karma", "relations_ruined_or_bad_karma"})
        for cue, samples in notices.items():
            self.assertLess(len(samples), RATE*.4, cue)
            self.assertGreater(np.std(samples), .002, cue)
            self.assertLess(np.std(samples), .025, cue)
            self.assertLess(np.max(np.abs(samples)), .16, cue)
            self.assertAlmostEqual(samples[-1], 0, places=5)
        self.assertLess(len(notices["quest_started"]), len(notices["quest_completed_or_good_karma"]))

    def test_english_bank(self):
        manifest = json.loads((TAKES / "lines.json").read_text(encoding="utf-8"))
        tags = set(PA)
        for npc in self.p.npcs:
            for k, txt, _, _ in voiced_lines(npc):
                if not txt.get(LANG):
                    continue
                tag = take_id(CAST[npc.targetname], k)
                self.assertNotIn(tag, tags)
                tags.add(tag)
                self.assertEqual(manifest[tag]["text"], txt[LANG])
                self.assertNotIn("[short pause]", txt[LANG])
        for tag in tags:
            f = TAKES / (tag + ".wav")
            info = audio.wav_info(f)
            self.assertTrue(info.source_ready(), tag)
            self.assertEqual(audio.audio_hash(f), manifest[tag]["pcm"])
            if tag in BEATS:
                self.assertGreaterEqual(info.duration, BEATS[tag][2])


if __name__ == "__main__":
    unittest.main()
