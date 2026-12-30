"""Checks for the street visible through the two canteen windows."""
import re
import unittest
from unittest.mock import MagicMock

from architecture import District, Surface
import canteen_view as street
from landing import WASH, BACKSPLASH
from surface_check import Map


class Windows(unittest.TestCase):
    def setUp(self):
        m = District()
        street.openings(m, WASH, Surface(BACKSPLASH, .1875, .1875))
        gates = [e.split("solid\n")[0]+"}\n" for e in m.entities
                 if '"classname" "func_areaportal"' in e]
        self.assertEqual(len(gates), 2)
        # Real VMF control blocks with the model stripped and number
        # assigned, as in the VBSP entity lump. Reverse the ID order.
        self.entities = "".join(e.replace("entity\n{", 'entity\n{\n"portalnumber" "%d"' % (2-i))
                                for i, e in enumerate(gates)).encode()
        self.bsp = MagicMock(spec=Map)
        self.bsp.read.return_value = self.entities
        self.points = [(x, y, z) for left, right, y in ((486, 642, 657), (862, 1018, 670))
                       for x, z in ((left, 27), (right, 27), (right, 119), (left, 119))]*2
        self.areas = [(0, 0), (2, 1), (2, 3)]
        self.cuts = [(0, 0, 0, 0, 0), (2, 2, 0, 4, 354), (1, 2, 4, 4, 358),
                     (2, 1, 8, 4, 355), (1, 1, 12, 4, 359)]
        self.bsp.rows.side_effect = lambda i, fmt: iter({20: self.areas, 21: self.cuts, 41: self.points}[i])

    def test_common_room_separate_cuts(self):
        result = street.inspect_canteen(self.bsp)
        self.assertEqual(result["areas"], [1, 2])
        self.assertEqual(result["depths"], {"baltic_view_564": 657, "baltic_view_940": 670})
        self.points[13] = (1018, 670, 28)
        with self.assertRaisesRegex(ValueError, "Incorrect portal cut"):
            street.inspect_canteen(self.bsp)

    def test_two_numbers_one_hull(self):
        # What LUMP_CLIPPORTALVERTS contained before staggering the cuts.
        self.points[:] = [(486, 665, 27), (486, 665, 119),
                          (1018, 665, 119), (1018, 665, 27)]*4
        with self.assertRaisesRegex(ValueError, "Incorrect portal cut"):
            street.inspect_canteen(self.bsp)

    def test_missing_or_closed_gate(self):
        for key, wrong in ((b'"StartOpen" "1"', b'"StartOpen" "0"'),
                           (b'"portalnumber" "2"', b'"portalnumber" "1"'),
                           (b'baltic_view_940', b'baltic_view_564')):
            self.bsp.read.return_value = self.entities.replace(key, wrong, 1)
            with self.assertRaisesRegex(ValueError, "canteen portal"):
                street.inspect_canteen(self.bsp)

    def test_scenery_has_no_second_population_or_pickups(self):
        m = District()
        street.street_view(m)
        kinds = set()
        for entity in m.entities:
            keys = dict(re.findall(r'"(\w+)" "([^"]*)"', entity))
            kind = keys["classname"]
            kinds.add(kind)
            if kind == "prop_dynamic_override":
                self.assertEqual(keys.get("solid"), "0")
                self.assertEqual(keys.get("DisableBoneFollowers"), "1")
                self.assertNotIn("targetname", keys)
        self.assertLessEqual(kinds, {"func_detail", "prop_static", "prop_dynamic_override",
                                     "light", "env_fog_controller"})


if __name__ == "__main__":
    unittest.main()
