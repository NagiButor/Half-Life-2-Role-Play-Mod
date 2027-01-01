"""Cover the two regressions found at the West Station clock."""
import unittest

import numpy as np

from meridian import HERE, steps
from meridian_glazed_shed import measure, verify


class GlazedShed(unittest.TestCase):
    def test_fixed_camera_for_both_switches(self):
        tour = (HERE / "meridian_glazed_shed.txt").read_text(encoding="utf-8")
        shots = [cmd for flags, cmd in steps(tour) if flags == "shot"]
        labels = ["settle", "lit", "cover", "off", "return", "clear"]
        self.assertEqual([cmd.split("BENCH_")[-1] for cmd in shots[:6]], labels)
        for cmd in shots[:6]:
            # A shot without setang resets to the default view.
            self.assertIn("setang 0 -90 0", cmd.split(";"))

    def test_glass_and_opaque_populations_are_disjoint(self):
        off = np.full((300, 300, 3), 30, dtype=np.float32)
        cover = off.copy()
        cover[:180, :] = [240, 10, 10]
        lit = off + 80
        lit[:180, :] += 16
        row = measure(lit, cover, off)
        self.assertEqual((row["samples"], row["median_frame"], row["median_pane"]), (54000, 80, 96))
        verify(row)
        with self.assertRaisesRegex(ValueError, "mask"):
            measure(lit, off, off)
        # A pane can fail locally even if its median still looks plausible.
        lit[:30, :] = off[:30, :]
        with self.assertRaisesRegex(ValueError, "erased"):
            verify(measure(lit, cover, off))
        with self.assertRaisesRegex(ValueError, "excessive"):
            verify(measure(off + 130, cover, off))


if __name__ == "__main__":
    unittest.main()
