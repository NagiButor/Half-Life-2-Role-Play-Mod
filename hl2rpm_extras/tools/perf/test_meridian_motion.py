import tempfile
import unittest
from pathlib import Path

import meridian
import meridian_motion as motion


def recording(scene="ep2_outland_06"):
    trace, cuts = [], []
    for label, index, speed, _ in motion.SHOTS:
        x, y, z, pitch, yaw = motion.VIEWS[scene][index]
        cuts.append(dict(label=label, frames=120, cut_frame=len(trace)))
        for i in range(1, 121):
            pos = (yaw + speed * i / 60 + 180) % 360 - 180
            trace.append(dict(frame=len(trace)+1, seconds=(len(trace)+1)/60, frame_ms=16.0,
                              x=x, y=y, z=z, pitch=pitch, yaw=pos))
    return scene, cuts, trace


class MotionTests(unittest.TestCase):
    def test_all_tours_match_frame_and_capture_modes(self):
        for scene in motion.VIEWS:
            with self.subTest(scene=scene):
                text = motion.route(scene)
                self.assertEqual(text.count("shot,spin|"), 3)
                for frames in (True, False):
                    route = meridian.prepare_route(text, frames, frames, 6, frames, False)
                    self.assertIn("BENCH_wetpan", route)
                    self.assertEqual(route.count("rpm_record_frames 300"), int(frames))

    def test_checks_yaw_wrap_and_keeps_spikes_during_camera_cuts(self):
        for scene in motion.VIEWS:
            with self.subTest(scene=scene):
                key, cuts, trace = recording(scene)
                trace[1]["frame_ms"] = 300
                trace[120]["frame_ms"] = 89
                output = motion.analyze(key, cuts, trace)
                self.assertEqual(output["route"]["frames"], 8*120)
                self.assertEqual(output["route"]["worst"]["frame_ms"], 89)
                self.assertEqual(output["spin"]["yaw_rate"], 35)
                self.assertEqual(output["wetpan"]["yaw_rate"], -26)

    def test_rejects_stuck_camera_missing_cuts_and_midpoint_skips(self):
        for error in ("stopped", "shift", "pitch", "teleport", "missing", "wrong_cut", "short"):
            scene, cuts, trace = recording()
            pan = trace[240:360]
            if error == "stopped":
                for row in pan:
                    row["yaw"] = pan[0]["yaw"]
            if error == "shift":
                pan[60]["x"] += 10
            if error == "pitch":
                pan[60]["pitch"] += 4
            if error == "teleport":
                pan[60]["yaw"] += 27
            if error == "missing":
                cuts.pop()
            if error == "wrong_cut":
                cuts[2]["cut_frame"] += 1
            if error == "short":
                trace.pop()
            with self.subTest(error=error), self.assertRaises(ValueError):
                motion.analyze(scene, cuts, trace)

    def test_use_only_exported_actor_tables(self):
        with tempfile.TemporaryDirectory() as tmp:
            story, game = Path(tmp)/"src", Path(tmp)/"game"
            def put(rel):
                f = story / "scripts" / rel
                f.parent.mkdir(parents=True, exist_ok=True)
                f.write_text(rel)
            for key in ("world/factions.txt", "rpg/rpg.txt", "rpg/events.txt",
                        "npcs/c27_emil.txt", "dialogs/c27_emil.txt", "npcs/notes.md",
                        "hl2rpm_pbr.txt", "vscripts/warmup.nut"):
                put(key)
            with self.assertRaisesRegex(ValueError, "c27_pump"):
                meridian.stage_story(story, game, "c27_pump")
            self.assertFalse(game.exists())
            put("world/c27_pump.txt")
            manifest = meridian.stage_story(story, game, "c27_pump")
            self.assertEqual(len(manifest), 6)
            self.assertEqual(len(manifest["scripts/npcs/c27_emil.txt"]), 64)
            self.assertEqual((game/"scripts/world/c27_pump.txt").read_text(), "world/c27_pump.txt")
            self.assertFalse((game/"scripts/hl2rpm_pbr.txt").exists())
            self.assertFalse((game/"scripts/vscripts").exists())

    def test_story_ui_language_is_a_single_matching_setting(self):
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            cfg = root / "cfg/config.cfg"
            self.assertEqual(meridian.story_language(root, ""), "")
            cfg.parent.mkdir()
            cfg.write_text('cl_rpm_language "1"\nbind E +use\ncl_rpm_language 2\necho unrelated\n')
            self.assertEqual(meridian.story_language(root, ""), "cl_rpm_language 2\n")
            self.assertEqual(meridian.story_language(root, "cl_rpm_language 0\n"), "")
            cfg.write_text('cl_rpm_language "2";echo unrelated\n// cl_rpm_language 2\n')
            self.assertEqual(meridian.story_language(root, ""), "")

    def test_dialogue_tours_follow_the_packaged_take(self):
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            def file(name, data=b"audio"):
                path = root / name
                path.parent.mkdir(parents=True, exist_ok=True)
                path.write_bytes(data)
                return path
            bell = "sound/city27/west/bell.wav"
            file(bell)
            file("sound/dialogs/c27_mara/english/3.wav")
            file("sound/city27/west/notes.txt")
            file("sound/ambient/yard/noise.wav")
            self.assertEqual(meridian.story_audio(root, False), {bell: root / bell})
            with self.assertRaisesRegex(ValueError, "No City"):
                meridian.story_audio(root, True)
            name = "scenes/dialogs/c27_mara/english/3.vcd"
            take = "dialogs/c27_mara/english/3_28d3fe2329c6a354.wav"
            file(name, ('    event speak "' + take.replace("/", "\\") + '"').encode())
            with self.assertRaisesRegex(ValueError, "Missing dialogue"):
                meridian.story_audio(root, True)
            file("sound/" + take)
            self.assertEqual(set(meridian.story_audio(root, True)), {bell, name, "sound/" + take})
            file(name, b'event speak "dialogs/c27_teo/english/3.wav"')
            with self.assertRaisesRegex(ValueError, "Unexpected"):
                meridian.story_audio(root, True)


if __name__ == "__main__":
    unittest.main()
