import unittest

import numpy as np

from meridian_grille import check, score


class GrilleTests(unittest.TestCase):
    def setUp(self):
        self.clean = np.full((1080, 1920), 145, dtype=np.uint8)

    def rail(self, level):
        image = self.clean.copy()
        image[669:672, 705:818] = level
        return score(image, self.clean)

    def test_lit_and_visible(self):
        valid = dict(shader="DEFERRED_BRUSH", clear=self.rail(36), fog=self.rail(126))
        check(valid)
        self.assertEqual(valid["clear"]["dark_pixels"], 339)
        self.assertEqual(valid["fog"]["dark_pixels"], 0)
        for changes in (dict(shader="LightmappedGeneric"), dict(clear=self.rail(145)),
                        dict(fog=self.rail(44))):
            with self.subTest(changes=changes), self.assertRaises(ValueError):
                check({**valid, **changes})

    def test_no_unsigned_wrap(self):
        self.assertEqual(self.rail(215)["dark_pixels"], 0)

    def test_wrong_control(self):
        with self.assertRaises(ValueError):
            score(self.clean, self.clean[:720, :1280])
        with self.assertRaises(ValueError):
            score(self.clean, self.clean + 25)
