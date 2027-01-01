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

    def test_condition_marker_survives_game_export_and_editor_import(self):
        from dlgedit import exporter, importer, kv

        def round_trip():
            doc = kv.parse(kv.dumps(exporter.Exporter(self.p).quests_kv()))
            return importer._read_quest(doc.block("Quests").block(KIN), ["english"], "english", "")

        exported = round_trip()
        self.assertEqual([o.target for o in exported.stages[0].objectives], ["kin_list", ESZTER])
        for stage in exported.stages[1:]:
            obj, = stage.objectives
            self.assertTrue(obj.marker)
            self.assertEqual((obj.type, obj.target), ("cond", ESZTER))
            self.assertEqual(obj.conditions[0]["name"], "kin_done")
        # Toggling the marker off must keep the anchor editable.
        self.p.quest(KIN).stages[1].objectives[0].marker = False
        hidden = round_trip().stages[1].objectives[0]
        self.assertEqual(hidden.target, ESZTER)
        self.assertFalse(hidden.marker)

    def test_outcomes_round_trip_and_match_only_fired_events(self):
        from dlgedit import exporter, importer, kv, model
        doc = kv.parse(kv.dumps(exporter.Exporter(self.p).quests_kv()))
        written = importer._read_quest(doc.block("Quests").block(KIN), ["english"], "english", "")
        saved = model.Quest.from_dict(written.to_dict())
        self.assertEqual(saved.outcomes, self.p.quest(KIN).outcomes)
        self.detained()
        seen = lambda: [key for key, text in saved.outcomes if key in self.s.events]
        self.assertEqual(seen(), ["kin_detained"])
        self.s.dead.add(WARD)
        self.arrive(ESZTER, "shelter")
        self.assertTrue(self.fire("kin_unheld"))
        self.assertEqual(seen(), ["kin_detained", "kin_unheld"])

    def test_journal_rejects_dangling_duplicate_or_blank_entries(self):
        from dlgedit import validate
        q = self.p.quest(KIN)
        good = list(q.outcomes)
        for row in (("missing_event", good[0][1]), good[0], ("kin_death", west.en(" "))):
            q.outcomes = good + [row]
            self.assertTrue(any(i.severity == "error" and "итог задания" in i.message
                                for i in validate.validate(self.p, check_files=False)))

    def test_warning_before_introductions_only_tracks_the_woman(self):
        self.s.flags.add("kin_whisper")
        self.choose(ESZTER, 0, 14)
        self.assertFalse(self.fire("kin_to_baggage"))
        self.assertTrue(self.fire("kin_start"))
        self.assertTrue(self.fire("kin_to_baggage"))
        self.assertFalse(self.fire("kin_to_baggage"))
        self.assertEqual(self.s.quests[KIN], ["active", 1])
        quest = next(q for q in self.p.quests if q.id == KIN)
        self.assertEqual([x.target for x in quest.stages[1].objectives], [ESZTER])
        self.assertNotIn("kin_confided", self.s.flags)
        self.rescue()
        self.assertFalse(self.fire("kin_to_booth"))

    def test_guard_dies_after_call_before_handover(self):
        self.report()
        self.assertTrue(self.fire("kin_to_booth"))
        self.assertEqual(self.s.quests[KIN], ["active", 2])
        self.s.dead.add(WARD)
        self.assertTrue(self.fire("kin_empty_booth"))
        self.assertEqual(self.s.quests[KIN], ["active", 3])
        self.assertFalse(self.fire("kin_to_baggage"))
        self.choose(ESZTER, 0, 16)
        self.assertTrue(self.fire("kin_to_baggage"))
        self.assertEqual(self.s.quests[KIN], ["active", 1])
        self.rescue()
        self.assertFalse(self.fire("kin_detained"))

    def test_warning_does_not_protect_passenger_or_restart_failed_job(self):
        self.start()
        self.assertFalse(self.fire("kin_to_baggage"))
        self.assertTrue(self.fire("kin_read"))
        self.choose(ESZTER, 0, 12)
        self.assertTrue(self.fire("kin_to_baggage"))
        self.s.dead.add(ESZTER)
        self.assertTrue(self.fire("kin_death"))
        self.assertTrue(self.fire("kin_fail"))
        self.arrive(ESZTER, "shelter")
        self.assertFalse(self.fire("kin_clear"))
        self.assertFalse(self.fire("kin_empty_booth"))
        self.assertFalse(self.fire("kin_start"))
        self.assertEqual(self.s.quests[KIN], ["failed", 1])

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

    def test_disclosures_follow_the_line_or_the_records(self):
        from pathlib import Path
        from dlgedit import model, world_export, world_import, kv
        who = self.npcs[ESZTER]
        self.assertEqual(who.intro_name, west.en("Passenger"))
        self.assertNotIn(who.name_flag, self.s.flags)
        self.talk(ESZTER)
        self.choose(ESZTER, 0, 10)
        self.assertNotIn(who.name_flag, self.s.flags)
        self.choose(ESZTER, 10, 11)
        self.assertIn(who.name_flag, self.s.flags)
        self.assertNotIn(self.npcs[HAVAS].name_flag, self.s.flags)
        self.fire("kin_weigh")
        self.assertIn(self.npcs[HAVAS].name_flag, self.s.flags)
        stage = Path(self.folder.name)
        (stage/"scripts/npcs").mkdir(parents=True, exist_ok=True)
        intro = dict(who.intro_name, russian="Пассажирка")
        who.intro_name = intro
        restored = model.NPC.from_dict(who.to_dict())
        data = world_export.npc_kv(self.p, restored)
        (stage/"scripts/npcs/passenger.txt").write_text(kv.dumps(data), encoding="utf8")
        clean = model.Project()
        clean.settings.base_language = "english"
        world_import.import_world(clean, str(stage), [])
        self.assertEqual(clean.npc(ESZTER).intro_name, intro)
        self.assertEqual(clean.npc(ESZTER).name_flag, who.name_flag)
        self.assertEqual(clean.npc(ESZTER).display_name, who.display_name)
        restored.name_flag = ""
        with self.assertRaisesRegex(ValueError, "introductory name"):
            world_export.npc_kv(self.p, restored)

    def test_compare_both_records_before_ever_meeting_her(self):
        self.assertTrue(self.fire("kin_weigh"))
        self.assertTrue(self.fire("kin_weigh"))
        self.assertNotIn(26, self.choices(HAVAS))
        self.assertNotIn(29, self.choices(ESZTER))
        self.assertTrue(self.fire("kin_read"))
        self.assertIn(26, self.choices(HAVAS))
        self.assertIn(29, self.choices(ESZTER))
        self.assertNotIn(12, self.choices(HAVAS))
        self.choose(HAVAS, 0, 26)
        self.assertNotIn(26, self.choices(HAVAS))
        self.assertNotIn("kin_lifted", self.s.flags)
        self.assertEqual(self.s.vars["trust."+HAVAS], -14)
        self.choose(ESZTER, 0, 13)
        self.assertFalse(self.fire("kin_introduced"))
        self.rescue()
        from dlgedit import logic
        self.assertTrue(logic.eval_conds(self.npcs[ESZTER].node(28).greeting, self.s, ESZTER))
        self.assertFalse(logic.eval_conds(self.npcs[ESZTER].node(19).greeting, self.s, ESZTER))
        self.assertNotIn("kin_named", self.s.flags)

    def test_compare_in_reverse_then_warn_her(self):
        self.assertTrue(self.fire("kin_read"))
        self.assertNotIn(26, self.choices(HAVAS))
        self.assertTrue(self.fire("kin_weigh"))
        self.choose(ESZTER, 0, 29)
        self.assertNotIn(29, self.choices(ESZTER))
        self.choose(ESZTER, 29, 12)
        self.assertNotIn(26, self.choices(HAVAS))
        self.rescue()

    def appeal(self, node=0, to=32):
        self.assertTrue(self.fire("kin_counter"))
        self.assertNotIn(to, self.choices(WARD))
        self.assertTrue(self.fire("kin_weigh"))
        self.arrive(ESZTER, "held", .14)
        self.assertNotIn(to, self.choices(WARD))
        self.arrive(ESZTER, "held")
        self.arrive(WARD, "report", 1.)
        self.assertNotIn(to, [o.next for o in self.replies(WARD, node)])
        self.arrive(WARD, "officer", 0.)  # Turns to face the speaker during dialogue.
        self.choose(WARD, node, to)
        self.arrive(WARD, "officer")
        self.assertNotIn(32, self.choices(WARD))
        self.assertNotIn(33, self.choices(WARD))
        self.assertFalse(self.fire("kin_counter"))
        self.assertTrue(self.fire("kin_voided"))
        self.assertIn("kin_held", self.s.flags)
        self.assertEqual(self.s.vars["trust."+ESZTER], -20)
        self.assertNotIn(19, [o.next for o in self.replies(HAVAS, 18)])
        self.assertFalse(self.fire("kin_returns"))
        self.arrive(ESZTER, "shelter")
        self.assertTrue(self.fire("kin_returns"))
        self.assertFalse(self.fire("kin_returns"))
        self.assertFalse(self.fire("kin_clear"))
        self.assertNotIn("kin_safe", self.s.flags)
        self.assertIn("kin_released", self.s.flags)

    def test_void_claim_preserves_betrayal_and_costs_only_its_reward(self):
        self.detained()
        self.appeal()
        self.assertEqual(self.s.vars["trust."+HAVAS], -20)
        self.assertTrue(self.fire("kin_strike"))
        self.assertFalse(self.fire("kin_strike"))
        self.assertNotIn("gw_listed", self.s.flags)
        self.arrive(HAVAS, "report", .8)
        self.assertFalse(self.fire("kin_card"))
        self.arrive(HAVAS, "report", 2.6)
        self.assertTrue(self.fire("kin_card"))
        self.assertFalse(self.fire("kin_card"))
        self.assertEqual(self.s.faction_rep[west.RESIDENTS], -1)
        self.assertEqual(self.s.faction_rep[west.CONTROL], -1)

    def test_appeal_after_clearance_keeps_preexisting_rail_privileges(self):
        self.s.flags.update({"gw_listed", "ws_cleared"})
        self.report()
        self.arrive(ESZTER, "held")
        self.assertFalse(self.fire("kin_detained"))
        self.assertTrue(self.fire("kin_detained_listed"))
        self.assertFalse(self.fire("kin_detained"))
        self.appeal(node=14)
        self.assertFalse(self.fire("kin_strike"))
        self.assertIn("gw_listed", self.s.flags)

    def test_appeal_valid_on_written_evidence_when_informant_dead(self):
        self.detained()
        self.s.dead.add(HAVAS)
        self.appeal(to=33)
        self.assertFalse(self.fire("kin_card"))
        self.assertIn(HAVAS, self.s.dead)

    def test_cannot_appeal_after_either_party_dies(self):
        self.detained()
        self.fire("kin_weigh")
        self.fire("kin_counter")
        for who in (ESZTER, WARD):
            self.s.dead.add(who)
            self.assertNotIn(32, self.choices(WARD))
            self.assertNotIn(33, self.choices(WARD))
            self.assertFalse(self.fire("kin_returns"))
            self.s.dead.remove(who)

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
        self.assertFalse(self.fire("kin_blank"))
        self.assertTrue(self.fire("kin_void"))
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
        self.assertTrue(self.fire("kin_blank"))
        self.assertFalse(self.fire("kin_void"))
        self.choose(ESZTER, 0, 13)
        self.rescue()
