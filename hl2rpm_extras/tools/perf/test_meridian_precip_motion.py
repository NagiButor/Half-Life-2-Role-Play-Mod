import json
from pathlib import Path
import tempfile
import unittest
from unittest.mock import patch
import numpy as np

from meridian_precip_motion import check_panstop, edge_rates, measure, score, transient_age


class SnowContrastTests(unittest.TestCase):
    def test_panstop_requires_registered_stop_and_hold(self):
        events = ("[tour-spin] step=2 sample=0 fps=60 yaw=-16.00000",
                  "[tour-spin] step=2 sample=120 fps=60 yaw=26.00000",
                  "[tour-spin] step=3 sample=0 fps=60 yaw=26.00000",
                  "[tour-spin] step=3 sample=120 fps=60 yaw=26.00000")
        log = "\n".join(events)
        check_panstop(log)
        for bad in (log.replace("step=3", "step=4"), log.replace("26.0", "26.1"),
                    log.replace("sample=120", "sample=119"), log.replace("fps=60", "fps=30"),
                    "\n".join(events[1:])):
            with self.subTest(log=bad), self.assertRaises(ValueError):
                check_panstop(bad)

    def test_edge_uses_clean_frame_and_signed_deltas(self):
        base = np.full((32, 64), 35, dtype=np.uint8)
        base[:, 32:] = 150
        now = base.copy()
        now[:, 31] = 125
        now[:, 33] = 99
        now[:, 0:3] = 125
        # Four columns straddle the edge, 60 are flat.
        np.testing.assert_allclose(edge_rates(base, now), [250., 50.])
        with self.assertRaisesRegex(ValueError, "flat regions"):
            edge_rates(base[:, :10], now[:, :10])

    def test_temporal_age_restarts_after_gap(self):
        base = np.full((32, 64), 35, dtype=np.uint8)
        base[:, 32:] = 112
        spot = base.copy()
        spot[4, 31] = 125
        # 8 + 2 consecutive samples, of which 5 were at least four old.
        a = transient_age(base, [spot] * 8 + [base] + [spot] * 2)
        self.assertEqual((a["edge_hits"], a["max_age"]), (10, 8))
        self.assertEqual((a["age4_pct"], a["age8_pct"]), (50., 10.))
        self.assertEqual(a["flat_per_1000"], 0.)
        self.assertIsNone(transient_age(base, [base])["age4_pct"])
        with self.assertRaisesRegex(ValueError, "Need frames"):
            transient_age(base, [])
        with self.assertRaisesRegex(ValueError, "registered"):
            transient_age(base, [spot[:7]])

    @patch("meridian_precip_motion.read")
    def test_static_snow_at_both_hours(self, read):
        with tempfile.TemporaryDirectory() as tmp:
            run = Path(tmp)
            names = ["fine", "rain", "black", "ice", "ash", "flakes", "quiet"]

            def save():
                doc = dict(map="d1_trainstation_02", fov_desired=90,
                           steps=[dict(label=name) for name in names])
                (run / "summary.json").write_text(json.dumps(doc), encoding="utf-8")

            save()
            self.assertNotIn("nightice", measure(run))
            with self.assertRaisesRegex(ValueError, "Missing shots"):
                measure(run, ["nightice"])
            names.append("nightice")
            save()
            readings = measure(run)
            self.assertIn("nightice", readings)
            self.assertNotIn("flakes", readings)
            read.assert_any_call(run, "ice", 3)
            read.assert_any_call(run, "nightice", 3)


class DropContrastTests(unittest.TestCase):
    def test_exposure_compensation(self):
        flat = np.full((64, 128), 84, dtype=np.uint8)
        self.assertEqual(score((flat, flat + 12, flat + 9)), [0., 0., 0.])

    def test_changes_both_directions(self):
        base = np.full((64, 128), 84, dtype=np.uint8)
        flash = base.copy()
        flash[:, 1:3] += 20
        flash[:, 6:7] -= 15
        flash[:, 11:13] += 8
        bright, peak, dark = score((base, flash, base))
        self.assertAlmostEqual(bright, 4 * 100 / 128)
        self.assertAlmostEqual(peak, 2 * 100 / 128)
        self.assertAlmostEqual(dark, 100 / 128)
        self.assertEqual(score((flash, flash, base)), [0., 0., 0.])
