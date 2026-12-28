"""Exercise authored choices using the same data that drives the CK preview."""
from pathlib import Path
import json
import tempfile
import unittest

import story as west
from cast import BEATS, CAST, LANG, PA, TAKES, take_id
from dlgedit import audio, logic, model, validate


class Transfer(unittest.TestCase):
    def setUp(self):
        self.folder = tempfile.TemporaryDirectory()
        self.addCleanup(self.folder.cleanup)
        self.p = west.make_project(Path(self.folder.name))
        self.s = logic.SimState()
        self.s.map = west.STATION
        self.npcs = {n.targetname: n for n in self.p.npcs}
        self.events = {e.id: e for e in self.p.events}
        self.assertTrue(self.fire("ws_arrival"))

    def fire(self, name):
        e = self.events[name]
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

    def test_ordinary_berth(self):
        self.choose(west.WARD, 0, 10)
        self.assertTrue(self.fire("ws_crossed"))
        self.assertTrue(self.fire("ws_left_behind"))
        self.assertEqual(self.s.items[west.SLIP], 0)
        self.assertNotIn("ws_reported", self.s.flags)
        self.assertFalse(self.fire("ws_unlisted"))
        self.assertFalse(self.fire("ws_honour"))

    def test_gallery_cannot_claim_twice(self):
        self.assertTrue(self.fire("ws_crossed"))
        self.assertTrue(self.fire("ws_unlisted"))
        self.assertFalse(self.fire("ws_slips"))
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

    def test_ck_validation(self):
        errors = [i.message for i in validate.validate(self.p, check_files=False) if i.severity == "error"]
        self.assertEqual(errors, [])
        self.assertEqual(len(self.p.events), len(self.events))
        self.assertEqual(len(self.p.npcs), len(self.npcs))

    def test_english_bank(self):
        manifest = json.loads((TAKES / "lines.json").read_text(encoding="utf-8"))
        tags = set(PA)
        for npc in self.p.npcs:
            for k, txt, _, _ in model.iter_voiced_texts(npc):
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
