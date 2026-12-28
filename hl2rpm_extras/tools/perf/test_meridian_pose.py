import unittest

import numpy as np

from meridian_pose import expand, measure


class SilhouetteTests(unittest.TestCase):
    def test_dilation_never_changes_time_or_wraps(self):
        mask = np.zeros((3, 10, 10), dtype=bool)
        mask[1, 0, 0] = True
        expanded = expand(mask, 2)
        self.assertEqual(expanded.sum(), 9)
        self.assertTrue(expanded[1, :3, :3].all())
        self.assertEqual(mask.sum(), 1)

    @staticmethod
    def sample():
        empty = np.full((2, 80, 180), 224, dtype=np.uint8)
        frames = np.repeat(empty[:1], 109, axis=0)
        for t, frame in enumerate(frames):
            x = 4 + abs(t % 60 - 30) * 4
            frame[10:70, x:x + 14 + t % 12] = 30
        return frames, empty

    def test_matching_and_trailing_pixels(self):
        raw, sky = self.sample()
        clean = measure(raw, sky, raw)
        self.assertEqual(clean["frames"], 85)
        self.assertEqual(clean["background"]["mae"], 0)
        self.assertEqual(clean["interior"]["mae"], 0)
        ghost = raw.copy()
        ghost[3:] = np.minimum(ghost[3:], raw[:-3])
        score = measure(raw, sky, ghost)
        self.assertGreater(score["background"]["percent"], 1)
        holes = raw.copy()
        holes[:, 30:38, :] = 224
        self.assertGreater(measure(raw, sky, holes)["interior"]["percent"], 1)

    def test_reject_missing_movement(self):
        raw, sky = self.sample()
        for trial in (raw[:50], np.repeat(raw[:1], len(raw), axis=0)):
            with self.assertRaises(ValueError):
                measure(raw, sky, trial)
        with self.assertRaises(ValueError):
            measure(raw, np.zeros_like(sky), raw)


if __name__ == "__main__":
    unittest.main()
