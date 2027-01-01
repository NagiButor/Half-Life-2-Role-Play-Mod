"""Sanity checks for the capture protocol and the optical aperture."""
import math
from pathlib import Path
import re
import tempfile
import unittest

import numpy as np

from meridian_portrait import pair, timing


class PortraitTest(unittest.TestCase):
    def setUp(self):
        scratch = tempfile.TemporaryDirectory()
        self.addCleanup(scratch.cleanup)
        self.root = Path(scratch.name)

    def trace(self, name, frames, pos=20):
        p = self.root / (name + ".csv")
        t = 0
        rows = ["frame,seconds,frame_ms,x,y,z,pitch,yaw"]
        for number, dt in enumerate(frames):
            t += dt / 1000
            rows.append(f"{number},{t:.8f},{dt},{pos},0,0,7,78")
        p.write_text("\n".join(rows), encoding="utf-8")
        return p

    def test_wall_clock_average_excludes_post_capture(self):
        a = self.trace("old", [10, 30, 10, 30, 1000])
        b = self.trace("new", [10] * 10)
        d = pair(a, b, .09)
        self.assertAlmostEqual(d["before"]["mean_fps"], 50)
        self.assertEqual(d["before"]["over60"], 2)
        self.assertEqual(d["before"]["late_pct"], 50)
        self.assertEqual(d["before"]["worst_ms"], 30)
        self.assertEqual(d["after"]["over60"], 0)
        self.assertEqual(d["after"]["frames"], 8)

    def test_reject_short_corrupt_or_unpaired(self):
        a = self.trace("short", [20] * 30)
        b = self.trace("other", [20] * 30, pos=96)
        c = self.trace("nan", [20] * 10 + [math.nan])
        with self.assertRaises(ValueError):
            timing(a, 3)
        with self.assertRaises(ValueError):
            pair(a, b, .4)
        with self.assertRaises(ValueError):
            timing(c, .1)
        a.write_text(a.read_text().replace("\n2,", "\n6,"))
        with self.assertRaises(ValueError):
            timing(a, .2)

    def test_aperture_area_and_symmetry(self):
        # Integrate the actual shader taps, including the central sample.
        # A disk has mean squared radius 1/2 and covariance I/4.
        src = Path(__file__).resolve().parents[3] / "materialsystem/stdshaders"
        text = (src / "hl2rpm_dof_ps30.fxc").read_text(encoding="ascii")
        disk = text.split("kAperture[", 1)[1].split("};", 1)[0]
        samples = [(0., 0.)] + [(float(x), float(y)) for x, y in re.findall(
            r"float2\(\s*(-?\d+\.\d+),\s*(-?\d+\.\d+)\s*\)", disk)]
        taps = np.array(samples)
        r2 = np.sum(taps ** 2, axis=1)
        self.assertLessEqual(max(r2), 1)
        self.assertLess(np.max(np.diff(np.sort(np.append(r2, 1)))), .12)
        self.assertAlmostEqual(np.mean(r2), .5, delta=.05)
        np.testing.assert_allclose(taps.mean(axis=0), 0, atol=.03)
        np.testing.assert_allclose(taps.T @ taps / len(taps), np.eye(2) / 4, atol=.04)


if __name__ == "__main__":
    unittest.main()
