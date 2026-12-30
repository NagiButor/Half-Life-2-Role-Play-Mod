"""Between Blows. Exercise the same event order used by the server."""
import unittest

import between_blows as run
import story
from dlgedit import logic
from headway import BOARD, EXCHANGE, FUSE, GENSET
from test_story import CampaignCase


class BetweenBlows(CampaignCase):
    def setUp(self):
        super().setUp()
        self.s.map = story.ROAD
        self.order = run.ORDER
        self.merchant, self.prisoner = run.FERENC, run.EDA

    def use(self, target, confirm=False):
        hits = []
        for name, event in self.events.items():
            if event.target != target or event.on not in ("use", "confirm_use"):
                continue
            if self.fire(name, confirm):
                hits.append(name)
        return hits

    def paper(self):
        self.assertEqual(self.use(BOARD), ["hb_copy"])
        self.assertEqual(self.s.items[self.order], 1)
        self.assertTrue(self.fire("hb_start"))
        self.assertEqual(self.s.quests[run.JOB], ["active", 0])
        self.assertEqual(self.use(BOARD), ["hb_read"])
        self.assertEqual(self.s.items[self.order], 1)

    def escape(self):
        self.assertFalse(self.fire("hb_steps"))
        self.assertFalse(self.fire("hb_step_safe"))
        self.s.npc_zones.add((self.prisoner,"hb_at_sill"))
        self.assertFalse(self.fire("hb_step_sill"))
        self.s.post_seconds[self.prisoner] = .3
        self.assertTrue(self.fire("hb_step_sill"))
        self.assertFalse(self.fire("hb_step_safe"))
        self.s.npc_zones.add((self.prisoner,"hb_at_safe"))
        self.assertTrue(self.fire("hb_step_safe"))
        self.assertTrue(self.fire("hb_steps"))
        self.assertFalse(self.fire("hb_steps"))

    def test_early_power_cut_has_a_consequence_and_no_toggle_exploit(self):
        self.assertFalse(self.use(GENSET))
        self.assertEqual(self.use(GENSET, True), ["hb_off"])
        self.assertNotIn("hb_restart", self.s.flags)
        self.assertTrue(self.fire("hb_motor_back"))
        self.assertTrue(self.fire("hb_free_back"))
        self.assertTrue(self.fire("hb_surface_0"))
        self.assertTrue(self.fire("hb_lost_1"))
        self.assertTrue(self.fire("hb_bury_1"))
        self.assertFalse(self.fire("hb_surface_1"))
        self.assertEqual(self.use(GENSET, True), ["hb_reset"])
        self.assertFalse(self.use(GENSET, True))
        self.assertEqual(self.use(FUSE, True), ["hb_alone"])
        for _ in range(2):
            self.assertFalse(self.fire("hb_motor_back"))
            self.assertTrue(self.fire("hb_free_back"))
            self.assertFalse(self.fire("hb_surface_0"))
            self.assertFalse(self.fire("hb_surface_1"))
        self.escape()
        self.paper()

    def test_three_ways_to_cut_the_branch_are_exclusive(self):
        for code in (False, True):
            for paper in (False, True):
                for repair in (34, 35):
                    for intel in (6, 7):
                        self.s = logic.SimState()
                        self.s.map = story.ROAD
                        self.s.skills["repair"], self.s.stats["int"] = repair, intel
                        if code:
                            self.s.flags.add("hb_code")
                        if paper:
                            self.s.flags.add("hb_copy")
                        reason = "hb_code_cut" if code else "hb_fix_cut" if repair==35 else (
                            "hb_deduce_cut" if paper and intel==7 else "hb_unknown")
                        self.assertEqual(self.use(FUSE, True), [reason], (code,paper,repair,intel))
                        self.assertEqual("hb_free" in self.s.flags, reason!="hb_unknown")
                        self.assertNotIn("hb_blackout", self.s.flags)
                        if reason!="hb_unknown":
                            self.assertEqual(self.use(GENSET, True), ["hb_split"])

    def test_no_lineman_even_before_job(self):
        self.s.dead.add(self.merchant)
        self.assertTrue(self.fire("hb_clerk"))
        self.assertFalse(self.s.quests.get(run.JOB))
        self.s.stats["int"] = 7
        self.s.skills["repair"] = 10
        self.assertEqual(self.use(FUSE, True), ["hb_unknown"])
        self.paper()
        self.assertEqual(self.use(FUSE, True), ["hb_deduce_cut"])
        self.assertNotIn("hb_blackout", self.s.flags)
        self.escape()
        self.s.map = story.LANDING
        self.choose(story.HANA,0,50)
        self.assertFalse(self.fire("hb_notice_when"))
        self.choose(story.HANA,50,51)
        self.assertTrue(self.fire("hb_notice_when"))
        self.assertFalse(self.fire("hb_notice_when"))
        for _ in range(2):
            self.assertTrue(self.fire("hb_notice_map_enter"))
            for hook in ("hb_notice_when", "hb_notice_map_enter"):
                notice, = self.events[hook].actions
                self.assertEqual((notice["target"], notice["input"]), ("ls_return23", "Enable"))
        self.assertNotIn("trust."+self.merchant,self.s.vars)
        self.assertEqual(self.s.items[story.SOUP],1)
        self.assertEqual(self.s.items[self.order],0)
        self.assertEqual(self.s.items["rpm_ration"],1)
        self.s.map = story.ROAD
        self.assertEqual(self.use(EXCHANGE, True), ["hb_return_sent"])
        self.assertNotIn("hb_certified",self.s.flags)

    def test_death_on_the_threshold_is_not_a_rescue(self):
        self.paper()
        self.assertEqual(self.use(GENSET,True),["hb_off"])
        self.s.dead.add(self.prisoner)
        self.assertTrue(self.fire("hb_dead"))
        self.assertTrue(self.fire("hb_fell"))
        self.assertFalse(self.fire("hb_talk"))
        self.assertFalse(self.fire("hb_step_sill"))
        self.assertFalse(self.fire("hb_steps"))
        self.s.map = story.LANDING
        self.choose(story.HANA,0,50)
        self.choose(story.HANA,50,52)
        self.assertEqual(self.s.items.get(story.SOUP,0),0)
        self.assertIn("hb_appeal", self.s.flags)
        self.assertNotIn(50,[o.next for o in self.replies(story.HANA,0)])
        self.assertNotIn(51,[o.next for o in self.replies(story.HANA,50)])
        self.assertGreater(self.s.vars["trust."+self.merchant],-25)
        self.assertFalse(any(o.trade for o in self.replies(self.merchant,0)))

    def test_claim_after_a_death_can_conceal_it_but_cannot_spend_the_players_bed(self):
        self.paper()
        self.choose(self.merchant,0,12)
        self.s.items[story.BUNK] = 1
        self.s.dead.add(self.prisoner)
        self.assertTrue(self.fire("hb_dead"))
        for node in (0,12,16):
            self.assertNotIn(17,[o.next for o in self.replies(self.merchant,node)])
        self.assertNotIn(11,[o.next for o in self.replies(self.merchant,0)])
        self.assertFalse(self.use(EXCHANGE))
        self.assertEqual(self.use(EXCHANGE,True),["hb_omit"])
        self.assertIn("hb_certified",self.s.flags)
        self.assertEqual(self.s.items[story.BUNK],1)
        self.assertEqual(self.s.items[self.order],0)
        self.assertNotIn("trust."+self.prisoner,self.s.vars)
        self.assertEqual(self.use(EXCHANGE,True),["hb_return_sent"])
        self.assertEqual(self.s.faction_rep[story.CONTROL],2)

    def test_witness_can_trade_only_before_a_threat(self):
        self.choose(self.merchant,0,10)
        self.s.stats["str"] = 5
        self.assertNotIn(15,[o.next for o in self.replies(self.merchant,11)])
        self.assertTrue(any(o.trade for o in self.replies(self.merchant,0)))
        self.s.stats["str"] = 6
        self.choose(self.merchant,11,15)
        self.assertTrue(logic.eval_conds(self.npcs[self.merchant].actor.packages[0].conditions,self.s))
        self.assertFalse(any(o.trade for o in self.replies(self.merchant,0)))
        self.assertEqual(self.use(FUSE,True),["hb_code_cut"])
        self.assertGreater(self.s.vars["trust."+self.merchant],-25)
        self.paper()
        self.s.map = story.LANDING
        self.choose(story.HANA,0,50)
        self.choose(story.HANA,50,52)
        self.assertLessEqual(self.s.vars["trust."+self.merchant],-25)

    def test_vendor_refusal_does_not_depend_on_dialog_entry(self):
        checks = self.npcs[self.merchant].actor.vendor["conditions"]
        for reason in ("hb_appeal", "hb_threat", "hb_no_clerk"):
            self.assertTrue(logic.eval_conds(checks,self.s))
            self.s.flags.add(reason)
            self.assertFalse(logic.eval_conds(checks,self.s))
            self.s.flags.remove(reason)

    def test_wire_fee_or_speech(self):
        for node in (13,14):
            self.s = logic.SimState()
            self.s.map = story.ROAD
            self.s.items["rpm_credits"] = 5
            self.s.skills["speech"] = 34
            self.assertNotIn(node,[o.next for o in self.replies(self.merchant,11)])
            self.s.items["rpm_credits"] = 6
            self.s.skills["speech"] = 35
            self.choose(self.merchant,11,node)
            self.assertEqual(self.s.items["rpm_credits"],6 if node==13 else 0)
            self.assertNotIn(node,[o.next for o in self.replies(self.merchant,11)])
            self.assertEqual(self.use(FUSE,True),["hb_code_cut"])

    def test_station_assignment_is_spent_not_reissued(self):
        self.paper()
        self.choose(self.merchant,0,12)
        self.assertNotIn(17,[o.next for o in self.replies(self.merchant,12)])
        self.s.items[story.BUNK] = 1
        self.s.flags.add("ls_key")
        self.assertNotIn(17,[o.next for o in self.replies(self.merchant,12)])
        self.s.flags.remove("ls_key")
        self.choose(self.merchant,12,17)
        self.assertEqual(self.s.items[story.BUNK],0)
        self.assertEqual(self.s.items[self.order],0)
        self.assertIn("hb_swap",self.s.flags)
        self.assertNotIn(17,[o.next for o in self.replies(self.merchant,0)])
        self.assertNotIn(10,[o.next for o in self.replies(story.OSKAR,0)])
        self.assertEqual(self.use(FUSE,True),["hb_code_cut"])
        self.assertNotIn("hb_certified",self.s.flags)

    def test_claim_requires_the_original_and_pays_once(self):
        self.paper()
        self.assertFalse(self.use(EXCHANGE))
        self.assertEqual(self.use(EXCHANGE,True),["hb_invoice"])
        self.assertEqual(self.s.items[self.order],0)
        self.assertEqual(self.s.faction_rep[story.RESIDENTS],-2)
        self.assertEqual(self.s.faction_rep[story.CONTROL],2)
        self.assertGreater(self.s.vars["trust."+self.prisoner],-25)
        self.choose(self.merchant,0,18)
        self.assertEqual(self.s.items["rpm_credits"],9)
        self.assertNotIn(18,[o.next for o in self.replies(self.merchant,0)])
        self.assertEqual(self.use(EXCHANGE,True),["hb_return_sent"])
        self.assertFalse(self.use(BOARD))
        self.assertNotIn(50,[o.next for o in self.replies(story.HANA,0)])
        self.s.map = story.LANDING
        self.assertFalse(self.fire("hb_notice_when"))
        self.assertFalse(self.fire("hb_notice_map_enter"))
        self.s.map = story.ROAD
        self.assertTrue(self.use(GENSET,True))
        self.escape()


if __name__ == "__main__":
    unittest.main()
