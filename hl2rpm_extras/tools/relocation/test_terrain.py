"""Geometry contracts for the native Hammer outdoor terrain."""
import math
import re
import unittest
from pathlib import Path
from tempfile import TemporaryDirectory

from architecture import District
from terrain import Ground, curve


def field(*_):
    return "nature/blendgrassdirt01", lambda x, y: (y+512)/1024, 32


def plane(x, y):
    return x + .125*y, y - .03125*x, 56 + x/16 + y/32


class Terrain(unittest.TestCase):
    def test_road_bend_changes_xy_without_breaking_the_common_edge(self):
        m = District()
        land = Ground(m, (-768, 0, 768), (-512, 512), plane, field, base=-224)
        self.assertEqual(land.count, 2)
        self.assertEqual(len(m.solids), 2)
        self.assertEqual(m.detail_count, 0)
        for x in (-768, -155.5, 0, 12, 480, 768):
            for y in range(-512, 513, 16):
                u, v, z = plane(x, y)
                self.assertAlmostEqual(land.height(u, v), z)
        for i, doc in enumerate(m.solids):
            self.assertEqual(doc.count("dispinfo"), 1)
            self.assertIn(f'"startposition" "[{-768 + i*768} -512 -224]"', doc)
            self.assertIn('"row8" "255 255 255 255 255 255 255 255 255"', doc)
            self.assertEqual(doc.count('"material" "tools/toolsnodraw"'), 5)
            self.assertEqual(doc.count('"material" "nature/blendgrassdirt01"'), 1)
            self.assertLess(doc.index("dispinfo"), doc.index("tools/toolsnodraw"))
        # All four attributes are measured from the same contiguous sheet.
        for label, stride in (("distances", 1), ("offsets", 3), ("alphas", 1)):
            pairs = [re.findall(r'"row\d+" "([^"]+)"', doc.split(label, 1)[1].split("}", 1)[0])
                     for doc in m.solids]
            self.assertEqual([len(rows) for rows in pairs], [9, 9])
            for a, b in zip(*pairs):
                self.assertEqual(a.split()[-stride:], b.split()[:stride])

    def test_preview_bakes_all_luxels_on_displacement_edges(self):
        from build_campaign import light_options
        m = District()
        Ground(m, (-768, 0, 768), (-512, 512), plane, field, base=-224)
        with TemporaryDirectory() as tmp:
            n = m.write(Path(tmp) / "verge.vmf")["displacements"]
        self.assertEqual(n, 2)
        self.assertIn("-fast", light_options("draft", [], 0))
        for quality in ("draft", "final"):
            flags = light_options(quality, ["bridge"], n)
            self.assertNotIn("-fast", flags)
            self.assertIn("-StaticPropLighting", flags)

    def test_props_follow_source_diagonals(self):
        # The peak sits on both first-row diagonals.
        def summit(x, y):
            return x, y, 100 if (x, y) == (128, 128) else 0
        land = Ground(District(), (0, 512), (0, 512), summit, field, power=2)
        for x in (64, 192):
            for y in (64, 192):
                self.assertEqual(land.point(x, y, 2), (x, y, 52))
        self.assertEqual(land.point(256, 384), (256, 384, 0))

    def test_culvert_is_not_a_solid(self):
        land = Ground(District(), (-384, 0, 384, 768), (-512, 512), plane,
                      lambda left, *_: None if left == 0 else field())
        self.assertEqual(land.count, 2)
        with self.assertRaisesRegex(ValueError, "No ground"):
            land.height(194, 0)

    def test_inverted_or_out_of_range_surfaces_do_not_compile(self):
        for project in (lambda x, y: (-x, y, 10), lambda x, y: (x, y, -1200),
                        lambda x, y: (x, y, math.nan), lambda x, y: (x+16384, y, 0)):
            with self.assertRaises(ValueError):
                Ground(District(), (0, 128), (0, 128), project, field)
        with self.assertRaisesRegex(ValueError, "lightmap"):
            Ground(District(), (0, 4096), (0, 512), plane, field)

    def test_survey_tangent_runs_through_the_bend(self):
        marks = [(0, -1, 0), (200, 10, .04), (400, 14, 0)]
        self.assertEqual(curve(200, marks), 10)
        for h in (-.001, .001):
            self.assertAlmostEqual((curve(200+h, marks)-10)/h, .04, places=5)


if __name__ == "__main__":
    unittest.main()
