"""Map compiler regression tests. Run in this directory via python -m unittest."""
import json
import tempfile
import unittest
from pathlib import Path

from meridian_cells import ROOT, DEMO, export, manifest, project


class MeridianCells(unittest.TestCase):
    def setUp(self):
        self.layout = json.loads((ROOT / "world_layout.json").read_text(encoding="utf-8-sig"))

    def test_landmarks_share_one_lattice_point(self):
        w = project(self.layout)
        for cell_id, cell in w["cells"].items():
            for link in cell["links"]:
                edge = w["links"][link["id"]]
                self.assertEqual(edge["anchors"][cell_id], link["xy"])
                self.assertEqual(edge["at"], [a + b for a, b in zip(cell["origin"], link["xy"])])
                self.assertTrue(all(abs(x) < 16384 for x in link["xy"]))

    def test_assembled_catalog_is_current(self):
        checked_in = ROOT.parents[1] / "scripts" / "meridian_cells.txt"
        self.assertEqual(manifest(project(self.layout), True), checked_in.read_text(encoding="ascii"))

    def test_two_way_test_gate(self):
        w = project(self.layout)
        with tempfile.TemporaryDirectory() as d:
            export(w, Path(d), True)
            for key, bsp in DEMO.items():
                doc = (Path(d) / f"{bsp}.vmf").read_text(encoding="ascii")
                self.assertIn('"classname" "trigger_changelevel"', doc)
                self.assertIn('"landmark" "rpm_t01"', doc)
                other = next(name for name in DEMO.values() if name != bsp)
                self.assertIn(f'"map" "{other}"', doc)
                x, y = w["links"]["t01"]["anchors"][key]
                self.assertIn(f'"origin" "{x} {y} 8"', doc)
            self.assertNotIn('rpm_gate_', manifest(w, False))

    def test_interior_returns_to_the_matching_street_door(self):
        w = project(self.layout)
        self.assertEqual(w["links"]["d_baggage"]["anchors"],
                         dict(station=[-616, 128], luggage=[744, 128]))
        self.assertEqual(w["links"]["d_sorting"]["anchors"],
                         dict(station=[-952, -904], luggage=[408, -904]))
        self.assertEqual([(s["landmark"], s["to"]) for s in w["cells"]["luggage"]["links"]],
                         [("rpm_d_baggage", "c27_station"), ("rpm_d_sorting", "c27_station")])
        for key in ("parent", "bsp"):
            room = self.layout["interiors"][0]
            old = room[key]
            room[key] = dict(parent="missing", bsp="c27_station")[key]
            with self.assertRaises(ValueError):
                project(self.layout)
            room[key] = old

    def test_reject_bad_door_coordinates_and_duplicates(self):
        room = self.layout["interiors"][0]
        d = room["entrances"][0]
        old = d["xy_hu"]
        for bad in ([2000, 0], [-616, .5], [True, 0], [], [0, 0, 0]):
            d["xy_hu"] = bad
            with self.assertRaises(ValueError):
                project(self.layout)
        d["xy_hu"] = old
        room["entrances"].append(d)
        with self.assertRaises(ValueError):
            project(self.layout)

    def test_invalid_data(self):
        def rejects(section, field, bad):
            row = self.layout[section][0]
            old, row[field] = row[field], bad
            with self.assertRaises(ValueError, msg=field):
                project(self.layout)
            row[field] = old

        rejects("transitions", "at", [1e4, 1e4])
        rejects("transitions", "at", [0, float("inf")])
        rejects("maps", "bsp", '../xx";test')
        rejects("maps", "rect", [-4096, -4096, 4096, 4096])
        rejects("maps", "bsp", self.layout["maps"][1]["bsp"])
        self.layout["transitions"].clear()
        with self.assertRaises(ValueError):
            project(self.layout)


if __name__ == "__main__":
    unittest.main()
