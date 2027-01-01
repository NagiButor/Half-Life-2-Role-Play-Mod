"""Next of Kin, from reading the clipboard through the visit to the square."""
import story as west
from kin_scene import ESZTER, HAVAS, KIN, LIAISONS, WARD, LEV
from test_story import CampaignCase


class NextOfKin(CampaignCase):
    def choices(self, actor):
        return [o.next for o in self.replies(actor, 0)]

    def arrive(self, actor, key, seconds=.3):
        self.s.npc_zones = {k for k in self.s.npc_zones if k[0] != actor}
        self.s.npc_zones.add((actor, "kin_at_" + key))
        self.s.post_seconds[actor] = seconds

    def start(self):
        self.assertNotIn(12, self.choices(HAVAS))
        self.talk(ESZTER)
        self.assertNotIn(12, self.choices(HAVAS))  # She has not told us her name.
        self.choose(ESZTER, 0, 10)
        self.choose(ESZTER, 10, 11)
        self.assertTrue(self.fire("kin_start"))
        self.assertEqual(self.s.quests[KIN], ["active", 0])

    def report(self):
        self.start()
        self.choose(HAVAS, 0, 12)
        self.assertNotIn(12, self.choices(HAVAS))
        self.assertFalse(self.fire("kin_call"))
        self.arrive(HAVAS, "order", 5.1)
        self.assertFalse(self.fire("kin_endorse"))
        self.s.post_seconds[HAVAS] = 5.3
        self.assertTrue(self.fire("kin_endorse"))
        self.arrive(HAVAS, "report", 3.2)
        self.assertFalse(self.fire("kin_call"))
        self.arrive(WARD, "officer")
        self.s.post_seconds[HAVAS] = 2.8
        self.assertFalse(self.fire("kin_call"))
        self.s.post_seconds[HAVAS] = 3.2
        self.assertTrue(self.fire("kin_call"))
        self.assertFalse(self.fire("kin_call"))
        self.assertFalse(self.fire("kin_detained"))
        self.assertNotIn(15, self.choices(ESZTER))

    def detained(self):
        self.report()
        self.arrive(ESZTER, "held", .15)
        self.assertFalse(self.fire("kin_detained"))
        self.s.post_seconds[ESZTER] = .3
        self.assertTrue(self.fire("kin_detained"))
        self.assertIn("gw_listed", self.s.flags)
        self.assertEqual(self.s.faction_rep[west.CONTROL], 2)
        self.assertEqual(self.s.faction_rep[LIAISONS], 3)
        self.assertEqual(self.s.faction_rep[west.RESIDENTS], -2)
        self.assertEqual(self.s.vars["trust."+ESZTER], -24)
        self.assertFalse(self.fire("kin_clear"))
        self.assertFalse(self.fire("kin_detained"))

    def rescue(self):
        self.assertFalse(self.fire("kin_clear"))
        self.arrive(ESZTER, "shelter")
        if "kin_named" in self.s.flags:
            self.assertFalse(self.fire("kin_clear"))
            self.assertTrue(self.fire("kin_retracted"))
            self.assertEqual(self.s.faction_rep.get(west.RESIDENTS, 0), 0)
        else:
            self.assertFalse(self.fire("kin_retracted"))
            self.assertTrue(self.fire("kin_clear"))
            self.assertEqual(self.s.faction_rep[west.RESIDENTS], 2)
        self.assertFalse(self.fire("kin_clear"))
        self.assertFalse(self.fire("kin_retracted"))
        self.assertIn("kin_done", self.s.flags)
        self.assertNotIn("gw_listed", self.s.flags)

    def test_station_upgrade_has_one_placement_per_new_resident(self):
        refs = self.p.maps[west.STATION].refs
        for who in (ESZTER, HAVAS):
            self.assertTrue(self.npcs[who].actor.shared_vitals)
            self.assertEqual(sum(r.type == "npc" and r.npc == who for r in refs), 1)

    def test_confession_closes_trade_only_when_lev_learns(self):
        self.detained()
        n = self.s.items.get(west.STUB, 0)
        self.choose(HAVAS, 18, 19)
        self.assertEqual(self.s.items[west.STUB], n+1)
        self.assertNotIn(19, [o.next for o in self.replies(HAVAS, 18)])
        self.s.map = west.SQUARE
        self.assertNotIn(42, self.choices(LEV))
        self.assertTrue(any(o.trade for o in self.replies(LEV, 0)))
        self.choose(LEV, 0, 43)
        self.assertNotIn(43, self.choices(LEV))
        self.assertFalse(any(o.trade for o in self.replies(LEV, 0)))
        self.assertEqual(self.s.vars["trust."+LEV], -24)

    def test_read_before_speaking_and_leave_message_once(self):
        self.assertTrue(self.fire("kin_read"))
        self.talk(ESZTER)
        self.choose(ESZTER, 0, 12)
        self.assertTrue(self.fire("kin_start"))
        self.assertNotIn(12, self.choices(HAVAS))
        self.rescue()
        self.choose(ESZTER, 19, 20)
        self.s.map = west.SQUARE
        before = self.s.items.get("rpm_ration", 0)
        self.choose(LEV, 0, 42)
        self.assertNotIn(42, self.choices(LEV))
        self.assertNotIn(43, self.choices(LEV))
        self.assertEqual(self.s.items["rpm_ration"], before+1)
        self.assertEqual(self.s.vars["trust."+LEV], 8)

    def test_kiosk_closed_before_departure(self):
        self.start()
        self.choose(HAVAS, 0, 11)
        self.choose(ESZTER, 0, 14)
        self.rescue()
        self.s.map = west.SQUARE
        self.s.dead.add(LEV)
        self.assertTrue(self.fire("sq_stand_closed"))
        self.s.map = west.STATION
        self.assertNotIn(20, [o.next for o in self.replies(ESZTER, 19)])

    def test_no_resurrection_or_reward_for_killing_claimant(self):
        self.s.dead.add(ESZTER)
        self.assertTrue(self.fire("kin_death"))
        self.assertFalse(self.fire("kin_start"))
        self.assertFalse(self.fire("kin_fail"))
        self.assertNotIn(KIN, self.s.quests)
        self.assertNotIn(11, self.choices(HAVAS))
        self.assertNotIn(12, self.choices(HAVAS))

    def test_killed_en_route_fails_open_job(self):
        self.report()
        self.s.dead.add(ESZTER)
        self.assertTrue(self.fire("kin_death"))
        self.assertTrue(self.fire("kin_fail"))
        self.arrive(ESZTER, "held")
        self.assertFalse(self.fire("kin_detained"))
        self.assertFalse(self.fire("kin_start"))
        self.assertNotIn("gw_listed", self.s.flags)
        self.assertEqual(self.s.quests[KIN], ["failed", 0])

    def interrupt(self, who, role):
        self.start()
        self.choose(HAVAS, 0, 12)
        self.s.dead.add(who)
        self.assertTrue(self.fire("kin_interrupted_"+role))
        self.arrive(WARD, "officer")
        self.arrive(HAVAS, "report", 3.2)
        self.assertFalse(self.fire("kin_call"))
        self.choose(ESZTER, 0, 16)
        self.rescue()
        self.assertIn(who, self.s.dead)

    def test_informant_killed_on_way_to_post(self):
        self.interrupt(HAVAS, "clerk")

    def test_guard_killed_on_way_to_post(self):
        self.interrupt(WARD, "unit")

    def test_killing_informant_after_call_cannot_withdraw_report(self):
        self.report()
        self.s.dead.add(HAVAS)
        self.assertFalse(self.fire("kin_interrupted_clerk"))
        self.arrive(ESZTER, "held")
        self.assertTrue(self.fire("kin_detained"))
        self.assertNotIn("trust."+HAVAS, self.s.vars)

    def test_guard_dead_after_detention_does_not_erase_betrayal(self):
        self.detained()
        self.s.dead.add(WARD)
        self.assertFalse(self.fire("kin_unheld"))
        self.arrive(ESZTER, "shelter")
        self.assertTrue(self.fire("kin_unheld"))
        self.assertFalse(self.fire("kin_clear"))
        self.assertIn("kin_held", self.s.flags)
        self.assertEqual(self.s.vars["trust."+ESZTER], -24)

    def test_warning_in_transit_beats_report_but_has_a_cost(self):
        self.start()
        self.choose(HAVAS, 0, 12)
        self.arrive(HAVAS, "order", 5.3)
        self.assertTrue(self.fire("kin_endorse"))
        self.choose(ESZTER, 0, 15)
        self.assertGreater(self.s.vars["trust."+ESZTER], -25)
        self.arrive(WARD, "officer")
        self.arrive(HAVAS, "report", 3.2)
        self.assertFalse(self.fire("kin_call"))
        self.rescue()
        self.assertEqual(self.s.vars["trust."+ESZTER], -9)
        self.assertEqual(self.s.vars["trust."+HAVAS], -12)

    def test_must_check_the_order_even_if_the_clerk_was_already_at_control(self):
        self.start()
        self.arrive(WARD, "officer")
        self.arrive(HAVAS, "report", 15.)
        self.choose(HAVAS, 0, 12)
        self.assertFalse(self.fire("kin_call"))
        self.assertFalse(self.fire("kin_endorse"))
        self.arrive(HAVAS, "order", 3.)
        self.choose(ESZTER, 0, 15)
        self.s.post_seconds[HAVAS] = 9.
        self.assertFalse(self.fire("kin_endorse"))
        self.rescue()

    def test_pay_supplement_once(self):
        self.start()
        self.choose(HAVAS, 0, 11)
        self.s.items["rpm_credits"] = 5
        self.assertNotIn(14, self.choices(HAVAS))
        self.s.items["rpm_credits"] = 6
        self.choose(HAVAS, 0, 14)
        self.assertEqual(self.s.items["rpm_credits"], 0)
        self.assertNotIn(14, self.choices(HAVAS))
        self.assertEqual(self.s.vars["trust."+HAVAS], 4)
        self.choose(ESZTER, 0, 13)
        self.rescue()

    def test_intimidating_representative_costs_standing(self):
        self.start()
        self.s.stats["str"] = 6
        self.assertNotIn(15, self.choices(HAVAS))
        self.s.stats["str"] = 7
        self.choose(HAVAS, 0, 15)
        self.assertEqual(self.s.faction_rep[LIAISONS], -2)
        self.assertEqual(self.s.vars["trust."+HAVAS], -25)
        self.choose(ESZTER, 0, 13)
        self.rescue()

    def test_speech_requires_evidence(self):
        self.s.skills["speech"] = 35
        self.assertNotIn(13, self.choices(HAVAS))
        self.assertTrue(self.fire("kin_read"))
        self.s.skills["speech"] = 34
        self.assertNotIn(13, self.choices(HAVAS))
        self.s.skills["speech"] = 35
        self.choose(HAVAS, 0, 13)
        self.assertFalse(self.fire("kin_read"))
        self.assertTrue(self.fire("kin_blank"))
        self.assertNotIn(12, self.choices(ESZTER))
        self.choose(ESZTER, 0, 13)
        self.rescue()

    def test_infer_from_observation_not_remote_intelligence_check(self):
        self.s.stats["int"] = 6
        self.assertNotIn(12, self.choices(ESZTER))
        self.assertTrue(self.fire("kin_saw"))
        self.s.stats["int"] = 5
        self.assertNotIn(12, self.choices(ESZTER))
        self.s.stats["int"] = 6
        self.choose(ESZTER, 0, 12)
        self.assertNotIn("kin_sheet", self.s.flags)
        self.rescue()

    def test_steal_only_while_the_representative_is_counting(self):
        self.s.skills["sneak"] = 30
        self.assertTrue(self.fire("kin_read"))
        self.assertFalse(self.fire("kin_draw", True))
        self.arrive(HAVAS, "report")
        self.assertFalse(self.fire("kin_draw", True))
        self.arrive(HAVAS, "roll")
        self.s.skills["sneak"] = 29
        self.assertFalse(self.fire("kin_draw", True))
        self.s.skills["sneak"] = 30
        self.assertFalse(self.fire("kin_draw"))
        self.assertTrue(self.fire("kin_draw", True))
        self.assertFalse(self.fire("kin_draw", True))
        self.assertIn("kin_lifted", self.s.flags)
        self.choose(ESZTER, 0, 13)
        self.rescue()
