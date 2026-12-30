"""The canteen views and inhabited gallery of the canal tenement."""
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


class Inhabited(unittest.TestCase):
    def setUp(self):
        from landing import court
        m = District()
        court(m)
        self.items = [dict(re.findall(r'"(\w+)" "([^"]*)"', obj)) for obj in m.entities]
        self.scene = m

    def origins(self, name):
        from foundry import path
        return [tuple(map(float, e["origin"].split())) for e in self.items
                if e.get("model") == path(name)]

    def test_closed_kitchens_do_not_show_the_backing_plaster(self):
        faces = "\n".join(self.scene.detail + self.scene.entities).lower()
        for material in ("wood/wooddoor048a", "glass/glasswindow026a"):
            self.assertEqual(faces.count('"material" "'+material+'"'), 4)
        for material in ("wood/wooddoor048b", "glass/glasswindow037a"):
            self.assertNotIn(material, faces)

    def test_every_verandah_has_a_landing_door(self):
        doors = self.origins("gantry_door")
        ledges = self.origins("gantry_verandah")
        self.assertEqual((len(doors), len(ledges)), (4, 2))
        for x, y, z in ledges:
            hits = [(u, v) for u, v, w in doors
                    if abs(u-x) < 115 and abs(v-y) < 2 and w == z]
            self.assertEqual(len(hits), 1)
        # Attic rails enclose the paired leaves, independently of the
        # stepped gap between the ground and first floors.
        self.assertEqual(sorted(self.origins("bank_balcony")),
                         sorted((x, y-1, z) for x,y,z in self.origins("bank_casement")))
        self.assertEqual(len(self.origins("bank_balcony")), 2)

    def test_chimney_breasts_and_billboard_have_blank_tiles(self):
        for label in ("frost", "single", "blind", "paired"):
            for x, y, z in self.origins("gantry_"+label):
                if not -845 < y < -843:
                    continue
                for stack in (-530, 885):
                    self.assertGreater(abs(x-stack), 90)
                if z == 160:
                    self.assertGreater(abs(x-172), 126)

    def test_trim_has_no_floating_collision(self):
        from foundry import files, PREFIX, used
        joinery = ["gantry_"+k for k in ("paired", "single", "frost", "blind",
                                         "door", "verandah")]
        report = used({"models": self.scene.props})
        self.assertLessEqual(set(joinery), set(report))
        packed = set(files(report))
        for name in ("linden", "casein", "cutstone"):
            self.assertIn("materials/"+PREFIX+name+".vmt", packed)
        for ent in self.items:
            if any(k+".mdl" in ent.get("model", "") for k in joinery):
                self.assertEqual((ent["classname"], ent["solid"]), ("prop_static", "0"))
        # Both pipes on the canteen facade run clear of the windows.
        from landing import HALL_WINDOWS, UPPER_WINDOWS
        rear = [tuple(map(float, e["origin"].split())) for e in self.items
                if "gutter_drain" in e.get("model", "")]
        self.assertEqual(len(rear), 6)
        for x, y, z in rear:
            self.assertIn(z, (16, 20))
            if y == -35:
                for lo, hi, *_ in HALL_WINDOWS + UPPER_WINDOWS:
                    self.assertTrue(x+6 < lo or x-6 > hi)


if __name__ == "__main__":
    unittest.main()
