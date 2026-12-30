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

    def test_tyre_print_follows_displaced_faces_and_carries_uv_over_the_turn(self):
        m = District()
        g = Ground(m, (-160, 0, 160), (-96, 96),
                   lambda x, y: (x+725, y+375, 10), field, power=2)
        paint = "overlays/road_dirt_01b"
        path = [(600, 375, 0, -32), (720, 380, 2, -30), (833, 392, 4, -24)]
        g.wear(m, path, paint, advance=95)
        self.assertIn(paint, m.materials)
        self.assertEqual(len(m.entities), 2)
        a, b = (dict(re.findall(r'"([^"]+)" "([^"]+)"', e)) for e in m.entities)
        ids = [re.search(r'side\s*\{\s*"id" "(\d+)"', brush)[1] for brush in m.solids]
        self.assertEqual(a["sides"], ids[0])
        self.assertEqual(b["sides"], " ".join(ids))

        def xy(section, i):
            return tuple(u+v for u, v in zip(map(int, section["uv"+str(i)].split()),
                                              map(int, section["BasisOrigin"].split())))[:2]

        # The long direction in the mounted road material is V. In
        # an info_overlay this is 0 -> 1, even for a diagonal track.
        self.assertEqual((xy(a, 0), xy(a, 3)), ((600, 407), (600, 343)))
        self.assertEqual((xy(a, 1), xy(a, 2)), ((718, 410), (722, 350)))
        self.assertEqual((xy(a, 1), xy(a, 2)), (xy(b, 0), xy(b, 3)))
        self.assertAlmostEqual(float(a["EndV"]) % 1, float(b["StartV"]), places=4)
        for i, seg in enumerate((a, b)):
            self.assertEqual(seg["classname"], "info_overlay")
            self.assertEqual(seg["origin"], seg["BasisOrigin"])
            self.assertEqual(seg["origin"].split()[2], "13")
            self.assertAlmostEqual(float(seg["EndV"])-float(seg["StartV"]),
                                   math.dist(path[i][:2], path[i+1][:2])/95, places=4)

    def test_reject_backwards_or_oversize_overlay(self):
        m = District()
        g = Ground(m, range(0, 1056, 16), (-48, 48),
                   lambda x, y: (x, y, 0), field, power=2)
        a, b, c = (2, 0, 0, -16), (1022, 0, 0, -16), (1037, 0, 0, -16)
        for line, repeat in (([a], 1), ([a, b], 0), ([b, a], 1), ([a, c], 1)):
            with self.assertRaises(ValueError):
                g.wear(m, line, "overlays/road_dirt_01b", advance=repeat)
        self.assertEqual(m.entities, [])
        g.wear(m, [a, b], "overlays/road_dirt_01b")
        self.assertEqual(len(re.search(r'"sides" "([^"]+)"', m.entities[0])[1].split()), 64)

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
