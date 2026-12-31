import unittest

import numpy as np

from meridian_material_masks import measure, panel


class PanelTests(unittest.TestCase):
    def setUp(self):
        def solid(value):
            return np.full((6, 14, 3), value, dtype=np.float32)

        window = solid(0)
        window[:, :4] = 160
        box = solid(0)
        box[:, :, 1] = 190
        self.samples = dict(postoff=solid(1), postreal=window,
                            postmask=solid(220), postbounds=box,
                            postflat=np.roll(window, 3, axis=1),
                            restore=window.copy(), shiftNight=window * .2,
                            nightOff=solid(1))

    def test_moving_reflection_at_equal_contrast(self):
        data = measure(self.samples)
        self.assertTrue(all(data["checks"].values()))
        self.assertEqual(data["p90"]["postreal"], data["p90"]["postflat"])

    def test_unprojected_and_static(self):
        s = self.samples
        s["postbounds"] = s["postbounds"][..., [0, 2, 1]]
        s["postflat"] = s["postreal"]
        checks = measure(s)["checks"]
        self.assertFalse(checks["bounds_cover_panel"])
        self.assertFalse(checks["box_changes_direction"])

    def test_daylight_leak_and_nonrepeatable_probe(self):
        s = self.samples
        s["shiftNight"] = s["postreal"]
        s["restore"] = s["postoff"]
        checks = measure(s)["checks"]
        self.assertFalse(checks["daylight_returns"])
        self.assertFalse(checks["night_attenuation"])
        self.assertFalse(checks["box_changes_direction"])

    def test_wrong_field_shape(self):
        with self.assertRaisesRegex(ValueError, "16:9"):
            panel(np.zeros((768, 1024, 3), dtype=np.uint8), "postreal")
