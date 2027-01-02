"""A black pane and an unused renderer switch must both fail the test."""
import unittest

import numpy as np

from meridian import HERE, steps
from meridian_atelier import LABELS, measure, trace


class NorthLight(unittest.TestCase):
    def setUp(self):
        def sample(level):
            return [np.full((20, 20), k, dtype=np.float32)
                    for k in (level-1, level, level+3, 40, 185)]

        self.views = {k: sample(55) for k in LABELS}
        self.views["plain"] = sample(34)
        self.views["night"] = sample(5)

    def test_positive(self):
        report = measure(self.views)
        self.assertEqual(report["p90_abs_error"]["combined_separate"], 0)

    def test_failures_at_equal_mean_and_under_an_unchanged_toggle(self):
        pane = self.views["combined"][2]
        pane[:10] -= 17
        pane[10:] += 17
        with self.assertRaisesRegex(ValueError, "diverged"):
            measure(self.views)
        pane[:] = 58
        self.views["plain"] = self.views["combined"]
        with self.assertRaisesRegex(ValueError, "mask"):
            measure(self.views)

    def test_unchanged_at_night(self):
        self.views["night"] = self.views["combined"]
        with self.assertRaisesRegex(ValueError, "night"):
            measure(self.views)

    def test_tour_reaches_both_paths(self):
        route = (HERE / "meridian_atelier.txt").read_text(encoding="utf-8")
        shots = [cmd for flags, cmd in steps(route) if flags == "shot"]
        self.assertEqual([cmd.split("BENCH_")[-1] for cmd in shots], LABELS)
        log = ["[pbr] models/city27/west_north_light | DEFERRED_MODEL | glass=5 daylight=0"]
        current = 0
        for k, cmd in zip(LABELS, shots):
            self.assertIn("setpos 1367 -1310 -39;setang -38 -90 0", cmd)
            if "r_deferred_ibl_fused" in cmd:
                current = int(cmd.split("r_deferred_ibl_fused ")[1][0])
            cube = "maps/c27_square/fplus_tod/c1350" if k in ("projected", "mirror") else "-"
            log += ["BENCH_" + k, f"[probe-view] f20 combined={current} first={cube} second=-",
                    "[tour] step 5"]
        text = "\n".join(log)
        self.assertEqual(trace(text)["separate"], 0)
        with self.assertRaisesRegex(ValueError, "path"):
            trace(text.replace("combined=1", "combined=0"))
        with self.assertRaisesRegex(ValueError, "probe"):
            trace(text.replace("maps/c27_square/fplus_tod/c1350", "-"))
        with self.assertRaisesRegex(ValueError, "glass"):
            trace(text.replace("glass=5", "glass=0"))
        with self.assertRaisesRegex(ValueError, "shots"):
            trace(text.replace("BENCH_restore", ""))


if __name__ == "__main__":
    unittest.main()
