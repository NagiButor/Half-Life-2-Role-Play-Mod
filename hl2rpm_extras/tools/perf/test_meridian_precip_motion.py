import unittest
import numpy as np

from meridian_precip_motion import score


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
