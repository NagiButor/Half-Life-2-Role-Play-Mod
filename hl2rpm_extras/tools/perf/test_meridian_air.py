"""Numerical regression checks for the two live atmospheric tours."""
import unittest

import numpy as np

import check_air_lab as lab
import compare_spire as spire


class AirTest(unittest.TestCase):
    @staticmethod
    def panels():
        captures = {}
        for name in lab.STEPS:
            delta = {"dry": 60, "faroff": 50, "far": 6, "bsp": 55, "overcast": 38}.get(name, 18)
            view = np.full((720, 1280), 105, dtype=np.uint8)
            view[:, 400:495] += delta
            view[:, 785:880] += delta
            captures[name] = view
        return captures

    def test_both_camera_directions(self):
        scene = self.panels()
        scene["far"][:, 785:880] -= 1
        values = lab.measure(scene)
        self.assertEqual(values["far"], [.1, .12])
        self.assertEqual(lab.check(values), [])

    def test_wrong_depth_scale(self):
        views = self.panels()
        views["near"][:, 400:495] -= 14
        failures = lab.check(lab.measure(views))
        self.assertIn("near differs between layers", failures)
        self.assertIn("casters changed extinction", failures)

    def test_no_sky_or_flat_view(self):
        views = self.panels()
        views["dry"].fill(220)
        with self.assertRaises(ValueError):
            lab.measure(views)
        with self.assertRaises(ValueError):
            lab.panels(np.zeros((540, 960)))

    def test_spire_material_cut_is_separate_from_peak(self):
        views = {name: np.full((900, 1600), 110, dtype=np.float32) for name in spire.LABELS}
        views["rain"][362:412, 793:824] = 24
        views["key"][320:365, 772:780] = 245
        values = spire.measure(views)
        self.assertEqual(values["rain_upper_lower"], 86)
        self.assertEqual(values["rain_strut_lower"], 0)
        self.assertEqual(values["day_glint_above_body"], 135)
        self.assertEqual(values["indoor_air_mae"], 0)


if __name__ == "__main__":
    unittest.main()
