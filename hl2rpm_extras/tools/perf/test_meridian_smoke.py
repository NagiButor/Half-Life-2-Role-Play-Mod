"""Numerical checks for smoke in front of opaque TAA history."""
import struct
import unittest

import numpy as np

from meridian_smoke import luma_bins, matched, radial, ramp_samples, ring, strength


def fp16(x):
    return struct.unpack("e", struct.pack("e", x))[0]


def marking(base, layers, diffuse=True):
    observed = fp16(base)
    for opacity in layers:
        observed = fp16(observed - (opacity**2 if diffuse else opacity))
    weight = max(0., min(1., base - observed))
    response = max(0., min(1., (weight - .014) * 36.))
    return observed, weight, response


class OverlayTests(unittest.TestCase):
    def test_depth_rounding_is_not_smoke(self):
        for i in range(4097):
            _, _, response = marking(i / 4096, [0] * 4)
            self.assertEqual(response, 0)

    def test_thin_layer_can_stay_positive(self):
        observed, weight, response = marking(1.0, [.22])
        self.assertGreater(observed, 0)
        self.assertGreater(response, 0)
        self.assertAlmostEqual(weight, .22**2, delta=.001)

    def test_moving_smoke_releases_the_old_depth_silhouette(self):
        for depth in (0, .0625, .24, .5, .75, 1):
            # Geometry behind the jet always has valid old depth.
            # Reusing it as support for a moving cloud creates a halo.
            _, _, response = marking(depth, [.16])
            edge = max(0., 1. - 3.25 * response)
            self.assertEqual(edge, 0)
            self.assertAlmostEqual(marking(depth, [.21])[2], 1., places=4)

    def test_accumulation_does_not_depend_on_wall_distance(self):
        for base in (0, .035, .125, .25, .5, .875, 1):
            for layers in ([.3, .5, .2], [.025] * 14, [1], [.04], [.98, .4], [0, .4]):
                _, weight, _ = marking(base, layers)
                expected = min(1., sum(opacity**2 for opacity in layers))
                self.assertAlmostEqual(weight, expected, delta=.003)

    def test_plume_with_very_faint_individual_billows(self):
        layers = [10 / 255] * 8
        for base in (0., .12, 1.):
            self.assertEqual(marking(base, layers, diffuse=False)[2], 1.)
            self.assertEqual(marking(base, layers, diffuse=True)[2], 0.)

    def test_sheet_and_mist_with_same_transmittance(self):
        # The level fog around the Episode Two wire camera is made
        # of many faint particles, unlike the jet near the wheel.
        for base in (0, .1, .5, 1.):
            _, _, sheet = marking(base, [.4])
            _, _, mist = marking(base, [1 - .6**(1/24)] * 24)
            self.assertAlmostEqual(sheet, 1., places=4)
            self.assertEqual(mist, 0.)

    def test_motion_of_smooth_smoke_does_not_look_like_a_rim(self):
        for width, height in [(1280, 720), (1920, 1080)]:
            arc = ring((width, height))
            base = np.tile(np.arange(width, dtype=np.float32) * .025, (height, 1))
            for phase in (20, 42, 71):
                frame = base + phase
                _, strength90, fraction = strength(radial(frame, arc))
                self.assertLess(strength90, .1)
                self.assertEqual(fraction, 0)
            for sign in (-1, 1):
                frame = base + 40
                frame[arc[0][7], arc[1][7]] += sign * 13
                _, strength90, fraction = strength(radial(frame, arc))
                self.assertGreater(strength90, 6)
                self.assertGreater(fraction, .5)

    def test_match_profiles_excludes_different_brightness(self):
        a = luma_bins([np.array([[18] * 80 + [11] * 40, [9] * 100 + [1] * 20])])
        b = luma_bins([np.array([[17] * 40 + [8] * 60 + [64] * 70, [1] * 100 + [8] * 70])])
        self.assertEqual(matched(a, b), {"shared": 80, "before": .75, "after": 0.})
        with self.assertRaises(ValueError):
            matched(a, luma_bins([np.array([[51] * 90, [2] * 90])]))

    def test_ramp_rejects_dry_wheel_and_highlights(self):
        values = np.array([7, 8, 28, 56, 57])
        a = np.tile(np.array([values, [9, 1, 2, 3, 12]]), (200, 1, 1))
        bright, contour = ramp_samples(a)
        self.assertEqual(len(bright), 600)
        self.assertEqual(set(bright), {8, 28, 56})
        self.assertEqual(set(contour), {1, 2, 3})
        with self.assertRaises(ValueError):
            ramp_samples(np.zeros((100, 2, 221)))

    def test_invalid_image_size(self):
        with self.assertRaises(ValueError):
            ring((640, 480))


if __name__ == "__main__":
    unittest.main()
