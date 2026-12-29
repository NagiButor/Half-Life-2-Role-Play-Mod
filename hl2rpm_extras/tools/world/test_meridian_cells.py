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
                point = edge["arrive"] if edge["kind"] == "ride" and edge["b"] == cell_id else edge["at"]
                self.assertEqual(point, [a + b for a, b in zip(cell["origin"], link["xy"])])
                self.assertTrue(all(abs(x) < 16384 for x in link["xy"]))

    def mail(self):
        return dict(id="extra", minutes=12, departure="call", ticket="on_duty",
                    board_hu=[740, 130, -48], arrive_hu=[-210, 95, 0],
                    **{"from": "square", "to": "landing"})

    def test_ride_preserves_both_stops_and_one_departure(self):
        self.layout["services"] = [self.mail()]
        world = project(self.layout)
        route = world["links"]["d_ride_extra"]
        self.assertEqual(route["anchors"], {"square": [740, 130], "landing": [-210, 95]})
        self.assertEqual(route["floor"], {"square": -48, "landing": 0})
        self.assertNotEqual(route["arrive"], route["at"])
        text = manifest(world, True)
        self.assertEqual(text.count('"rpm_d_ride_extra"'), 3)
        self.assertEqual(text.count('"departures"'), 1)
        self.assertIn('"ticket" "on_duty"', text)
        self.assertIn('"minutes" "12"', text)
        for axis, a, b in zip("xy", route["at"], route["arrive"]):
            self.assertIn(f'"d{axis}" "{b-a}"', text)

    def test_recurring_service_has_no_one_shot_deadline(self):
        ride = self.mail()
        del ride["departure"]
        ride.update(interval=120, first=20)
        self.layout["services"] = [ride]
        text = manifest(project(self.layout), False)
        self.assertIn('"interval" "120"', text)
        self.assertIn('"first" "20"', text)
        self.assertNotIn('"departure"', text)
        for bad in (dict(interval=0), dict(interval=95), dict(interval=True), dict(first=-1),
                    dict(first=120), dict(first=1.5), dict(departure="due"), dict(interval=2880)):
            self.layout["services"] = [{**ride, **bad}]
            with self.assertRaises(ValueError):
                project(self.layout)
        for missing in ("interval", "first"):
            self.layout["services"] = [{k: v for k, v in ride.items() if k != missing}]
            with self.assertRaises(ValueError):
                project(self.layout)

    def test_reject_invalid_service_and_reserved_door(self):
        for bad in ({"from": "missing"}, {"to": "square"}, {"departure": ""},
                    {"ticket": 'bad"key'}, {"minutes": 0}, {"minutes": 1441},
                    {"minutes": True}, {"board_hu": [10000, 10000, 0]},
                    {"arrive_hu": [20, 20, 0.8]}):
            with self.subTest(bad=bad), self.assertRaises(ValueError):
                self.layout["services"] = [dict(self.mail(), **bad)]
                project(self.layout)
        self.layout["services"] = [self.mail(), self.mail()]
        with self.assertRaises(ValueError):
            project(self.layout)
        self.layout["services"] = []
        self.layout["interiors"][0]["entrances"][0]["id"] = "ride_extra"
        with self.assertRaises(ValueError):
            project(self.layout)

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

    def test_access_via_other_outdoor_cells(self):
        self.layout["interiors"].append(dict(
            id="test_apartment", bsp="test_nested", parent="test_court",
            offset_hu=[-16, 72], bounds_hu=[-640, -640, 640, 640],
            entrances=[dict(id="test_stairs", xy_hu=[144, -128], z_hu=[-48, 96])]))
        self.layout["subareas"].insert(0, dict(
            id="test_court", bsp="test_court", parent="square", offset_hu=[64, 0],
            bounds_hu=[-640, -640, 640, 640], entrances=[dict(id="test_arcade", xy_hu=[64, 288])]))
        w = project(self.layout)
        self.assertEqual(w["links"]["d_test_stairs"]["anchors"],
                         {"test_court": [144, -128], "test_apartment": [160, -200]})
        self.assertEqual(w["links"]["d_test_stairs"]["floor"],
                         {"test_court": -48, "test_apartment": 96})
        self.assertEqual(w["links"]["d_baggage"]["floor"], {"station": 0, "luggage": 0})
        for z in ([0], [0, True], [0, 16384], [0, 1.5]):
            self.layout["interiors"][-1]["entrances"][0]["z_hu"] = z
            with self.assertRaises(ValueError):
                project(self.layout)
        self.layout["subareas"][0]["parent"] = "test_apartment"
        with self.assertRaisesRegex(ValueError, "cyclic"):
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
