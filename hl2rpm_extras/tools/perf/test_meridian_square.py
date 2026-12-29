import tempfile
import unittest
from pathlib import Path

import meridian
import meridian_square as square


TEXT = Path(__file__).with_name("meridian_c27_square.txt").read_text(encoding="utf-8")


def run_capture():
    # Synthetic 20 Hz trace. Source records frames after the marked cut.
    timeline, rows = [], []
    for index, cmd in enumerate(line for line in TEXT.splitlines() if "|" in line):
        if index == 0:
            continue
        label = cmd.partition("BENCH_")[-1] or "setup%d" % index
        frames = 170
        timeline.append(dict(label=label, frames=frames, cut_frame=len(rows)))
        for tick in range(1, frames+1):
            dt = tick / 20
            if label.startswith("shelter"):
                x, y, z, pitch, yaw = 132, -36-89*dt+9, -42, 0, 0
            elif label[:-1] in square.VIEWS:
                (x, y, z, pitch, yaw), delta = square.VIEWS[label[:-1]]
                yaw = (yaw + delta*dt + 180) % 360 - 180
            else:
                x = y = z = pitch = yaw = 0
            rows.append(dict(frame=len(rows)+1, frame_ms=50, seconds=(len(rows)+1)/20,
                             x=x, y=y, z=z, pitch=pitch, yaw=yaw))
    return timeline, rows


class SquareTests(unittest.TestCase):
    def test_setup_and_two_passes(self):
        route = meridian.prepare_route(TEXT, True, True, 8, True, False)
        self.assertEqual(route.count("rpm_record_frames 300"), 1)
        self.assertEqual(route.count("+moveright"), 2)
        self.assertEqual(route.count("-moveright"), 2)
        self.assertEqual(route.count("noclip"), 2)
        for label, (pose, speed) in square.VIEWS.items():
            x, y, z, pitch, yaw = pose
            for direction in "01":
                shot = next(s for s in route.splitlines() if "BENCH_" + label + direction in s)
                self.assertIn(f"setpos {x} {y} {z};setang {pitch} {yaw} 0", shot)
                if speed:
                    self.assertIn("shot,spin", shot)
                    self.assertIn(f"cl_weather_tour_spin_speed {speed};", shot)

    def test_excludes_brake_but_includes_slow_cut(self):
        cuts, rows = run_capture()
        rows[cuts[2]["cut_frame"]]["frame_ms"] = 350
        rows[cuts[3]["cut_frame"]]["frame_ms"] = 110
        result = square.analyze(cuts, rows)
        self.assertEqual(len(result["takes"]), 12)
        self.assertEqual(result["poses"]["crossing1"], -22)
        self.assertEqual(result["poses"]["shelter0"], 712)
        self.assertEqual(result["overall"]["frames"], 12*170)
        self.assertEqual(result["overall"]["worst"]["frame_ms"], 110)
        self.assertNotIn("slowest_60", result["overall"])

    def test_catches_obstruction_sideways_drift_and_missing_pan(self):
        for label, axis, amount in (("shelter1", "y", 13), ("shelter0", "x", 2),
                                    ("crossing0", "yaw", 7), ("car1", "z", 2)):
            with self.subTest(label=label, axis=axis):
                cuts, rows = run_capture()
                frame = next(t["cut_frame"] for t in cuts if t["label"] == label)
                rows[frame+82][axis] += amount
                with self.assertRaisesRegex(ValueError, label):
                    square.analyze(cuts, rows)

    def test_rejects_a_pose_inside_collision_even_with_noclip(self):
        with tempfile.TemporaryDirectory() as path:
            root = Path(path)
            (root / "summary.json").write_text('{"map": "c27_square"}')
            (root / "hl2rpm").mkdir()
            (root / "hl2rpm" / "console.log").write_text("setpos into world, use noclip to unstick yourself!")
            with self.assertRaisesRegex(ValueError, "hull"):
                square.verify(root)

    def test_rejects_misaligned_cuts_and_truncation(self):
        cuts, rows = run_capture()
        with self.assertRaises(ValueError):
            square.analyze(cuts[:-1], rows)
        with self.assertRaises(ValueError):
            square.analyze(cuts, rows[:-1])
        cuts[9]["cut_frame"] += 1
        with self.assertRaises(ValueError):
            square.analyze(cuts, rows)


if __name__ == "__main__":
    unittest.main()
