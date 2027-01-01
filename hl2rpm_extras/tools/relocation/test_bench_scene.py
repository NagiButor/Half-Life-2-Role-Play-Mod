"""The two sides of the platform and what can be learnt there."""
from bench_scene import EAST, WEST, IRMA, OTTO, EARSHOT
from kin_scene import ESZTER, HAVAS, KIN, WARD
from test_story import CampaignCase
import story as west


class Waiting(CampaignCase):
    def setUp(self):
        super().setUp()
        self.s.zone = EARSHOT
        self.s.npc_zones.update(((OTTO, EARSHOT), (IRMA, EARSHOT),
                                 (HAVAS, "ws_trolley"), (ESZTER, "ws_steps")))
        self.s.active_markers = {OTTO: EAST, IRMA: WEST}

    def replies_to(self, actor):
        return {o.next for o in self.replies(actor, 0)}

    def hear(self):
        self.assertNotIn(14, self.replies_to(ESZTER))
        self.assertFalse(self.fire("ws_price"))
        for cue in ("check", "window", "price"):
            self.assertFalse(self.fire("ws_warning"))
            self.assertTrue(self.fire("ws_"+cue))
            self.assertFalse(self.fire("ws_"+cue))
        self.assertTrue(self.fire("ws_warning"))

    def test_nearby_is_not_seated(self):
        self.s.zone = ""
        self.assertFalse(self.fire("ws_check"))
        self.s.zone = EARSHOT
        self.s.active_markers[IRMA] = EAST
        self.assertFalse(self.fire("ws_check"))
        self.s.active_markers.pop(IRMA)
        self.assertFalse(self.fire("ws_check"))
        self.s.active_markers[IRMA] = WEST
        self.assertTrue(self.fire("ws_check"))
        self.s.active_markers.pop(OTTO)
        self.assertFalse(self.fire("ws_window"))

    def test_stops_if_someone_is_missing_or_detained(self):
        self.assertTrue(self.fire("ws_check"))
        for who in (IRMA, OTTO, ESZTER, HAVAS, WARD):
            self.s.dead.add(who)
            self.assertFalse(self.fire("ws_window"))
            self.s.dead.remove(who)
        self.assertTrue(self.fire("ws_window"))
        self.s.flags.add("kin_named")
        self.assertFalse(self.fire("ws_price"))
        self.s.flags.remove("kin_named")
        self.s.npc_zones.remove((HAVAS, "ws_trolley"))
        self.assertFalse(self.fire("ws_price"))
        self.assertFalse(self.fire("ws_warning"))

    def test_hearing_is_not_a_document_or_a_claim(self):
        self.hear()
        self.assertNotIn(KIN, self.s.quests)
        self.assertNotIn("kin_confided", self.s.flags)
        self.assertIn("kin_clerk_id", self.s.flags)
        self.assertFalse(self.s.flags.intersection({"kin_sheet", "kin_docket", "kin_named"}))
        self.assertNotIn(12, self.replies_to(HAVAS))
        self.assertNotIn(26, self.replies_to(HAVAS))
        self.assertNotIn(32, self.replies_to(WARD))
        self.assertIn(14, self.replies_to(ESZTER))
        self.assertTrue(self.fire("kin_read"))
        self.assertNotIn(14, self.replies_to(ESZTER))
        self.assertIn(12, self.replies_to(ESZTER))

    def test_the_woman_must_get_away_before_supper(self):
        self.hear()
        self.choose(ESZTER, 0, 14)
        self.assertTrue(self.fire("kin_start"))
        self.assertFalse(self.fire("kin_clear"))
        self.assertNotIn(13, self.replies_to(OTTO))
        self.s.npc_zones.add((ESZTER, "kin_at_shelter"))
        self.s.post_seconds[ESZTER] = .4
        self.assertTrue(self.fire("kin_clear"))
        self.choose(IRMA, 0, 13)
        self.assertNotIn(13, self.replies_to(IRMA))
        self.choose(OTTO, 0, 13)
        self.assertNotIn(13, self.replies_to(OTTO))
        self.assertEqual(self.s.items[west.STUB], 1)
        self.assertEqual(self.s.vars["trust."+OTTO], 8)
        self.s.map = west.LANDING
        self.choose(west.HANA, 10, 11)
        self.assertEqual(self.s.items.get(west.STUB, 0), 0)

    def test_knowledge_survives_speakers_but_not_a_duplicate_reward(self):
        self.hear()
        self.s.dead.update((IRMA, OTTO))
        self.choose(ESZTER, 0, 14)
        self.assertTrue(self.fire("kin_start"))
        self.assertFalse(self.fire("ws_warning"))
        self.assertFalse(self.fire("ws_price"))

    def test_names_and_voices_are_not_interchangeable(self):
        refs = self.p.maps[west.STATION].refs
        for who, place in ((IRMA, WEST), (OTTO, EAST)):
            n = self.npcs[who]
            self.assertTrue(n.actor.shared_vitals)
            self.assertEqual(sum(r.type == "npc" and r.npc == who for r in refs), 1)
            self.assertEqual(sum(r.type == "marker" and r.name == place for r in refs), 1)
            self.assertEqual(n.actor.packages[0].ref, place)
            self.assertNotIn(n.name_flag, self.s.flags)
            for b in n.actor.barks:
                self.assertEqual(self.events["ws_"+b.value].actions,
                                 [west.action("bark", target=who, value="custom", cue=b.value)])
        self.hear()
        self.choose(OTTO, 0, 10)
        self.assertIn(self.npcs[IRMA].name_flag, self.s.flags)
        self.assertNotIn(self.npcs[OTTO].name_flag, self.s.flags)
        self.choose(IRMA, 0, 11)
        self.assertIn(self.npcs[OTTO].name_flag, self.s.flags)
