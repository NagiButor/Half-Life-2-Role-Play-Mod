"""Independent failures in the puddle mask, BRDF and planar reflection."""

import unittest

from PIL import Image

from check_meridian import measure_cobbles, verify_cobbles


def frame(water):
    base = Image.new("RGB", (1280, 720), (70, 70, 70))
    base.paste((water,) * 3, (140, 0, 510, 720))
    return base


class Cobbles(unittest.TestCase):
    def setUp(self):
        # 37% deep water, a 100 px linear transition and 53% wet stone.
        mask = Image.new("RGB", (1280, 720))
        mask.paste("white", (140, 0, 510, 720))
        rough = frame(10)
        for x in range(100):
            area = (510+x, 0, 511+x, 720)
            mask.paste((255-round(x*2.55),)*3, area)
            rough.paste((10+round(.7*x),)*3, area)
        half = Image.new("RGB", mask.size)
        half.paste("white", (140, 0, 320, 720))
        self.frames = dict(stoneWet=frame(104), stoneFlat=frame(72), stoneBack=frame(103),
                           stoneWater=mask, stoneRough=rough, stoneHalf=half,
                           stoneFilm=Image.new("RGB", mask.size))

    def check(self):
        return verify_cobbles(measure_cobbles(self.frames))

    def test_feathered_pool(self):
        result = self.check()
        self.assertEqual(result["half"], 18)
        self.assertEqual(result["jumps"], 0)
        self.assertLess(result["repeat"], 2)

    def test_hard_vertical_and_horizontal_edges(self):
        self.frames["stoneWater"].paste("black", (210, 502, 430, 647))
        self.assertEqual(measure_cobbles(self.frames)["jumps"], 2*(220+145))
        with self.assertRaisesRegex(ValueError, "Hard cut"):
            self.check()

    def test_shiny_rim_with_soft_mask(self):
        self.frames["stoneRough"] = Image.new("RGB", (1280, 720), (10,)*3)
        with self.assertRaisesRegex(ValueError, "polished"):
            self.check()

    def test_water_left_after_drainage(self):
        self.frames["stoneFilm"] = self.frames["stoneHalf"]
        with self.assertRaisesRegex(ValueError, "zero fill"):
            self.check()

    def test_planar_disabled_or_unstable(self):
        for fault, replacement in (("missing", self.frames["stoneFlat"]), ("unstable", frame(210))):
            with self.subTest(fault=fault), self.assertRaisesRegex(ValueError, "planar"):
                self.frames["stoneBack"] = replacement
                self.check()
