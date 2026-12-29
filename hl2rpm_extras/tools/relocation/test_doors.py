"""Regression checks for both sides of the West Station doors."""
from pathlib import Path
import math
import re
import tempfile
import unittest

from build_campaign import MAPS
from doorways import atlas


class Doors(unittest.TestCase):
    def test_compiled_sources_agree_with_atlas(self):
        graph = atlas()
        checked = 0
        for cell, spec in graph["cells"].items():
            name = spec["map"]
            if name not in MAPS:
                continue
            room = MAPS[name]()
            room.finish()
            for link in spec["links"]:
                edge = graph["links"][link["id"]]
                if edge["kind"] not in ("interior", "outdoor", "ride"):
                    continue
                self.assertIn(link["to"], MAPS)
                lm = link["landmark"]

                def ent(kind, suffix=""):
                    entities = [e for e in room.entities if f'"classname" "{kind}"' in e
                                and f'"targetname" "{lm}{suffix}"' in e]
                    self.assertEqual(len(entities), 1, (name, lm, kind))
                    return entities[0]

                x, y = link["xy"]
                z = graph["links"][link["id"]]["floor"][cell]
                self.assertIn(f'"origin" "{x} {y} {z + 48}"', ent("info_landmark"))
                ent("trigger_transition")
                mark = ent("info_target", "_entry")
                entry = re.search(rf'"origin" "(-?\d+) (-?\d+) {z + 5}"', mark)
                angles = re.search(r'"angles" "0 (\d+) 0"', mark)
                self.assertIsNotNone(entry, (name, lm))
                self.assertIsNotNone(angles, (name, lm))
                yaw = int(angles[1])
                self.assertLess(yaw, 360)
                dx, dy = int(entry[1]) - x, int(entry[2]) - y
                if edge["kind"] == "ride":
                    self.assertEqual((dx, dy), (0, 0))
                    self.assertEqual(yaw % 90, 0)
                else:
                    # Looking slightly towards the counter is intentional.
                    # Check the facing against the actual door normal so a
                    # reversed entry also fails on a cardinal heading.
                    self.assertEqual(dx * dy, 0, (name, lm))
                    distance = math.hypot(dx, dy)
                    self.assertGreater(distance, 32, (name, lm))
                    a = math.radians(yaw)
                    forward = (dx * math.cos(a) + dy * math.sin(a)) / distance
                    self.assertGreaterEqual(forward, math.cos(math.radians(30)), (name, lm))
                if edge["kind"] == "ride":
                    self.assertFalse(any(f'"targetname" "{lm}_use"' in e for e in room.entities))
                    if cell == edge["b"]:
                        self.assertFalse(any(f'"targetname" "{lm}_travel"' in e for e in room.entities))
                        continue
                travel = ent("trigger_changelevel", "_travel")
                self.assertIn(f'"landmark" "{lm}"', travel)
                self.assertIn(f'"map" "{link["to"]}"', travel)
                self.assertIn('"spawnflags" "2"', travel)
                if edge["kind"] != "ride":
                    self.assertIn(f'"OnPressed" "{lm}_travel,ChangeLevel,', ent("func_button", "_use"))
                checked += 1
        self.assertGreaterEqual(checked, 21)

    def test_chemist_uses_a_real_battery_contact(self):
        room = MAPS["c27_chemist"]()
        room.finish()

        def one(name):
            row, = [e for e in room.entities if f'"targetname" "{name}"' in e]
            return row
        self.assertIn('"classname" "prop_physics"', one("rx_battery"))
        self.assertIn('"filtername" "rx_battery"', one("rx_correct_cell"))
        self.assertIn('"filtername" "rx_correct_cell"', one("rx_terminals"))
        self.assertIn('"OnTrigger" "rx_contact,Trigger,', one("rx_terminals"))
        self.assertIn('"classname" "rpm_signal"', one("rx_contact"))
        self.assertIn('"sleepstate" "3"', one("rx_crab"))
        self.assertNotIn('rx_battery,Kill', one("rx_manual"))
        self.assertIn('rx_battery,Kill', one("rx_current"))
        self.assertIn('rx_back,Open', one("rx_manual"))
        self.assertNotIn('rx_inner,Open', one("rx_current"))
        self.assertIn('rx_inner,Open', one("rx_clear"))

    def test_returns_window_is_reachable_and_separate_from_the_shop_door(self):
        street = MAPS["c27_square"]()
        street.finish()
        for name, kind, at in (("rx_slot", "func_button", "-1635 -1675 3"),
                               ("rx_deposit", "func_brush", "-1635 -1673 -23")):
            matched = [e for e in street.entities if f'"targetname" "{name}"' in e]
            self.assertEqual(len(matched), 1)
            self.assertIn(f'"classname" "{kind}"', matched[0])
            self.assertIn(f'"origin" "{at}"', matched[0])
        self.assertTrue(any('"origin" "-1412 -1484 24"' in e and '"env_cubemap"' in e
                            for e in street.entities))

    def test_registered_square(self):
        g = atlas()
        link = g["links"]["d_westexit"]
        self.assertEqual(link["kind"], "outdoor")
        self.assertEqual(link["anchors"], {"station": [0, -1152], "square": [0, 1056]})
        self.assertIn("c27_square", MAPS)

    def test_revision_invalidates_edited_ai_graph(self):
        room = MAPS["c27_luggage"]()
        with tempfile.TemporaryDirectory() as d:
            vmf = Path(d, "room.vmf")
            r = room.write(vmf)["revision"]
            self.assertEqual(vmf.read_text().count(f'"mapversion" "{r}"'), 2)
            self.assertEqual(r, MAPS["c27_luggage"]().write(vmf)["revision"])
            room.node(21, 24, 320)
            new = room.write(vmf)["revision"]
            self.assertNotEqual(r, new)
            room.trim((10, 14, 220), (32, 38, 241), "tools/toolsplayerclip")
            self.assertNotEqual(room.write(vmf)["revision"], new)

    def test_claims_counter_is_walkable_directly_from_the_window(self):
        # Sweep the standing 32x32x72 hull through both sidesteps, then
        # across the entire width of the window back towards the entry.
        # This catches counter returns, rail posts and other square trim.
        # Models, sloped rails and sliding gates still need an in-game walk.
        room = MAPS["c27_luggage"]()
        for lo, hi in (((227.1, -32, 1), (267, 217, 72)),
                       ((227.1, 73, 1), (627, 181, 72)),
                       ((120, -32, 1), (267, 0, 72))):
            blocked = {b for b in room._boxes if all(
                b[i+3] > lo[i] and b[i] < hi[i] for i in range(3))}
            self.assertFalse(blocked, blocked)
        for label in ("mail_office", "mail_turn", "loading"):
            self.assertIn("city27/rail/" + label, room.materials)

    def test_luggage_is_standalone_and_repeatable(self):
        with tempfile.TemporaryDirectory() as folder:
            f = Path(folder, "c27_luggage.vmf")
            first = MAPS["c27_luggage"]().write(f)
            text = f.read_text(encoding="ascii")
            self.assertEqual(text.count('"classname" "info_player_start"'), 1)
            self.assertEqual(text.count('"targetname" "lg_left_case"'), 1)
            self.assertEqual(text.count('"targetname" "lg_vial"'), 1)
            self.assertNotIn("rpm_gate_", text)
            self.assertGreater(first["nodes"], 0)
            self.assertEqual(first, MAPS["c27_luggage"]().write(f))
            self.assertEqual(text, f.read_text(encoding="ascii"))


if __name__ == "__main__":
    unittest.main()
