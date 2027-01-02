"""Decisions at Press 4. Exercise the authored data, including off-route actions."""
from copy import deepcopy
from pathlib import Path
import tempfile
import unittest

import story
from blue_check import CHECK, JAN
from dlgedit import logic
from issue_shift import BLOCK, MOUTH, PIROSKA


class Laundry(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        with tempfile.TemporaryDirectory() as temp:
            cls.p = story.make_project(Path(temp))
        cls.events = {e.id:e for e in cls.p.events}
        cls.desk = {e.key:e for e in cls.p.terminals[0].entries}
        cls.lines = {(actor.targetname,n.id):n for actor in cls.p.npcs for n in actor.nodes}

    def setUp(self):
        self.s = logic.SimState()
        self.s.map = story.SQUARE
        self.s.hour = 8.55

    def use(self, obj):
        if not logic.eval_conds(obj.conditions, self.s):
            return False
        logic.run_actions(obj.actions, self.s, self.p)
        return True

    def event(self, key):
        e = self.events[key]
        if (e.map and e.map != self.s.map) or (e.once and key in self.s.events):
            return False
        if not self.use(e):
            return False
        self.s.events.add(key)
        return True

    def start(self, clue="post"):
        self.assertTrue(self.event("bc_read_"+clue))
        self.assertTrue(self.event("bc_begin"))
        self.assertEqual(self.s.quests[CHECK][0],"active")

    def say(self, actor, node):
        logic.run_actions(self.lines[actor,node].actions, self.s, self.p, actor)

    def answer(self, actor, node, index):
        return self.use(self.lines[actor,node].options[index])

    def arrived(self):
        self.s.flags.update(["ir_lodger","ir_lodger_served"])
        self.s.parcels.add(PIROSKA)

    def waiting(self):
        self.start()
        self.arrived()
        self.assertTrue(self.event("bc_read_slip"))
        self.assertTrue(self.event("bc_read_case"))
        self.say(PIROSKA,11)
        self.assertTrue(self.answer(PIROSKA,11,2))
        self.say(PIROSKA,13)

    def test_written_clues_are_independent_of_dialogue(self):
        self.start("case")
        self.assertFalse(self.use(self.desk["13"]))
        self.say(PIROSKA,10)
        self.assertIn("bc_name",self.s.flags)
        self.assertNotIn("bc_spoke",self.s.flags)
        self.assertFalse(self.answer(PIROSKA,0,5))
        self.say(JAN,10)
        self.assertTrue(self.answer(PIROSKA,0,5))
        self.assertTrue(self.use(self.desk["13"]))
        self.assertTrue(self.use(self.desk["13"]))
        self.assertFalse(self.use(self.desk["14"]))
        self.assertIn("COLLECTOR",self.desk["13"].text["english"])
        self.assertFalse(self.desk["13"].result)
        self.assertNotIn("bc_filed",self.s.flags)

    def test_inference_requires_the_window_and_intelligence(self):
        self.start("case")
        self.s.stats["int"]=6
        self.assertFalse(self.answer(PIROSKA,0,4))
        self.s.flags.add("bc_window")
        self.s.stats["int"]=5
        self.assertFalse(self.answer(PIROSKA,0,4))
        self.s.stats["int"]=6
        self.assertTrue(self.answer(PIROSKA,0,4))

    def test_persuasion_can_substitute_for_return_slip(self):
        self.start()
        self.say(PIROSKA,11)
        self.s.skills["speech"]=34
        self.assertFalse(self.answer(PIROSKA,11,3))
        self.s.skills["speech"]=35
        self.assertTrue(self.answer(PIROSKA,11,3))
        self.assertFalse(self.answer(PIROSKA,11,2))
        self.say(JAN,13)
        self.assertTrue(self.answer(PIROSKA,11,1))
        self.assertFalse(self.answer(PIROSKA,11,3))

    def test_bench_requires_both_people_both_lines_and_one_actual_packet(self):
        self.waiting()
        self.s.npc_zones.add((JAN,"sq_check_meet"))
        self.s.post_seconds = {JAN:10.,PIROSKA:10.}
        self.assertFalse(self.event("bc_apron"))
        self.s.npc_zones.add((PIROSKA,"sq_check_meet"))
        self.assertFalse(self.event("bc_press"))
        self.assertTrue(self.event("bc_apron"))
        self.assertFalse(self.event("bc_received"))
        self.assertTrue(self.event("bc_press"))
        self.s.speaking.add(PIROSKA)
        self.assertEqual(self.events["bc_press"].actions[0]["listener"],JAN)
        self.assertEqual(self.events["bc_apron"].actions[0]["listener"],PIROSKA)
        self.s.parcels.clear()
        self.assertFalse(self.event("bc_received"))
        self.s.parcels.add(PIROSKA)
        self.s = deepcopy(self.s)
        self.assertTrue(self.event("bc_received"))
        self.assertEqual(self.s.parcels,{JAN})
        self.assertTrue(self.event("bc_bench"))
        self.assertTrue(self.use(self.desk["14"]))
        self.assertFalse(self.event("bc_leave"))
        self.s.speaking.clear()
        self.assertTrue(self.event("bc_leave"))
        self.assertIn("bc_parted",self.s.flags)
        self.assertEqual(self.s.vars["trust."+JAN],17)
        self.assertEqual(self.s.vars["trust."+PIROSKA],12)
        self.assertFalse(self.event("bc_received"))
        self.assertFalse(self.answer(PIROSKA,11,5))
        self.assertFalse(self.use(self.desk["13"]))
        self.assertFalse(self.answer(JAN,12,2))

    def test_a_break_in_the_meeting_does_not_remove_the_register(self):
        for kind in ("dead","attacked"):
            with self.subTest(kind=kind):
                self.setUp()
                self.waiting()
                if kind == "dead":
                    self.s.dead.add(PIROSKA)
                else:
                    self.s.flags.add("attacked."+PIROSKA)
                self.assertTrue(self.event("bc_break"))
                self.assertNotIn("bc_waiting",self.s.flags)
                self.assertTrue(self.use(self.desk["13"]))
                self.assertTrue(self.answer(JAN,0,1))
                self.assertTrue(self.answer(JAN,12,2))
                self.say(JAN,22)
                self.assertTrue(self.event("bc_answer"))
                self.assertFalse(self.use(self.desk["15"]))
                self.assertNotIn("bc_met",self.s.flags)

    def test_report_and_supplementary_meal_are_single_use(self):
        self.start()
        self.assertFalse(self.use(self.desk["15"]))
        self.assertTrue(self.use(self.desk["13"]))
        self.s.faction_rep[story.CONTROL]=-10
        self.assertFalse(self.use(self.desk["15"]))
        self.s.faction_rep[story.CONTROL]=0
        self.assertTrue(self.use(self.desk["15"]))
        self.assertTrue(logic.eval_conds(self.desk["6"].conditions,self.s))
        self.assertTrue(self.event("bc_report"))
        self.assertEqual(self.s.faction_rep[story.CONTROL],2)
        self.assertTrue(self.use(self.desk["16"]))
        self.assertFalse(self.use(self.desk["15"]))
        self.assertTrue(self.use(self.desk["6"]))
        self.s.flags.add("tr_held")
        self.assertFalse(self.use(self.desk["6"]))
        self.assertEqual(self.s.items[story.STUB],1)
        self.assertEqual(self.s.faction_rep[story.RESIDENTS],-2)

    def test_denounced_from_a_low_standing_still_needs_clearance(self):
        self.start()
        self.s.faction_rep[story.CONTROL]=-2
        self.assertTrue(self.use(self.desk["13"]))
        self.assertTrue(self.use(self.desk["15"]))
        self.assertFalse(self.use(self.desk["6"]))
        self.assertTrue(self.event("bc_report"))
        self.assertEqual(self.s.faction_rep[story.CONTROL],0)
        self.assertFalse(self.use(self.desk["6"]))

    def test_cancellation_cannot_recall_an_issued_packet(self):
        self.s.flags.update(["ir_calls","ir_coat"])
        self.s.npc_zones.add((PIROSKA,MOUTH))
        self.s.post_seconds[PIROSKA]=2.0
        before=deepcopy(self.s)
        self.assertTrue(self.event("ir_lodger_pack"))
        self.s.flags.add("bc_filed")
        self.assertFalse(self.event("bc_refuse"))
        self.s=before
        self.s.flags.add("bc_filed")
        self.assertFalse(self.event("ir_lodger_pack"))
        self.assertTrue(self.event("bc_refuse"))
        self.assertIn("bc_refused",self.s.flags)
        self.assertNotIn("ir_lodger_served",self.s.flags)

    def test_intimidation_costs_trust_once_and_cannot_duplicate_the_packet(self):
        self.start()
        self.arrived()
        self.assertFalse(self.answer(PIROSKA,11,6))
        self.s.stats["str"]=6
        self.s.parcels.clear()
        self.assertFalse(self.answer(PIROSKA,11,6))
        self.s.parcels.add(PIROSKA)
        self.assertTrue(self.answer(PIROSKA,11,6))
        self.assertTrue(self.event("bc_take"))
        self.assertFalse(self.answer(PIROSKA,11,6))
        logic.run_actions(self.lines[PIROSKA,11].options[6].actions,self.s,self.p)
        self.assertEqual(self.s.items[BLOCK],1)
        self.assertEqual(self.s.vars["trust."+PIROSKA],-45)
        self.assertFalse(self.s.parcels)
        self.assertFalse(self.event("bc_received"))

    def test_linen_access_follows_delivery_and_survives_return(self):
        self.start()
        self.arrived()
        self.say(PIROSKA,15)
        self.assertFalse(self.event("bc_dock"))
        self.s.npc_zones.add((PIROSKA,"sq_check_sack"))
        self.s.post_seconds[PIROSKA]=1.5
        saved=deepcopy(self.s)
        self.s.dead.add(PIROSKA)
        self.assertFalse(self.event("bc_dock"))
        self.assertTrue(self.event("bc_missed"))
        self.assertEqual(self.s.quests[CHECK][0],"failed")
        self.s.map=story.WASH
        self.assertFalse(self.event("bc_pass_"+story.WASH))
        self.s=saved
        self.assertTrue(self.event("bc_dock"))
        self.assertFalse(self.s.parcels)
        self.assertTrue(self.event("bc_nights"))
        for here in (story.INDUSTRIAL,story.WASH,story.INDUSTRIAL):
            self.s.map=here
            self.assertTrue(self.event("bc_pass_"+here))
        self.assertNotIn("bc_missed",self.s.events)
        self.assertEqual(self.s.faction_rep[story.RESIDENTS],1)

    def test_both_killed_before_finding_the_first_note(self):
        self.s.dead.update([JAN,PIROSKA])
        self.start("slip")
        self.assertTrue(self.event("bc_lost"))
        self.assertEqual(self.s.quests[CHECK][0],"failed")
        self.assertFalse(self.use(self.desk["13"]))
        self.assertTrue(self.event("bc_read_post"))
        self.assertFalse(self.event("bc_begin"))
        self.assertTrue(self.p.npc(JAN).actor.shared_vitals)
        self.assertTrue(self.p.npc(PIROSKA).actor.shared_vitals)
