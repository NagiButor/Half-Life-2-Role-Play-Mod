"""The memory comparison must preserve detail, doors and visibility boundaries."""
from pathlib import Path
import re
import tempfile
import unittest
from itertools import count

from build_campaign import MAPS
from resident_benchmark import PROPERTY, resident, translate, route, ROUTES, SHIFT


class Comparison(unittest.TestCase):
    def test_translation_locks_texture_coordinates(self):
        text = '"uaxis" "[1 0 0 8] 0.25"\n"origin" "20 -10 2"\n"angles" "1 2 3"'
        result = translate(text, (-32, 66, -2), count(), count())
        self.assertIn('"uaxis" "[1 0 0 136] 0.25"', result)
        self.assertIn('"origin" "-12 56 0"', result)
        self.assertIn('"angles" "1 2 3"', result)

    def test_positions_match_in_local_space(self):
        for room in ROUTES:
            def views(joined):
                stops = route(room, joined)
                self.assertEqual(stops.count("shot,spin|"), 1)
                return re.findall(r"setpos (-?\d+) (-?\d+) (-?\d+);setang ([-\d ]+)", stops)
            a = views(False)
            b = views(True)
            self.assertEqual(len(a), 5)
            self.assertEqual(len(a), len(b))
            for here, there in zip(a, b):
                self.assertEqual(here[3], there[3])
                self.assertEqual(tuple(int(w) - int(v) for v, w in zip(here[:3], there[:3])), SHIFT[room])

    def test_no_changelevel_or_second_sky(self):
        with tempfile.TemporaryDirectory() as tmp:
            file = Path(tmp)/"all.vmf"
            self.assertNotIn("c27_resident", MAPS)
            joined = resident()
            report = joined.write(file)
            text = file.read_text(encoding="ascii")
            ids = re.findall('"id" "([0-9]+)"', text)
            self.assertEqual(len(ids), len(set(ids)))
            nodes = re.findall('"nodeid" "([0-9]+)"', text)
            self.assertEqual(len(set(nodes)), report["nodes"])
            for name in ("sky_camera", "info_player_start", "light_environment"):
                self.assertEqual(text.count(f'"classname" "{name}"'), 1)
            self.assertNotIn("trigger_changelevel", text)
            self.assertNotIn(",ChangeLevel,", text)
            for portal in ("towpath", "arch", "dispense"):
                self.assertNotIn(f"rpm_d_{portal}_entry", text)
                self.assertNotIn(f"rpm_d_{portal}_travel", text)
                self.assertEqual(text.count(f'"targetname" "rpm_d_{portal}_use"'), 1)
            self.assertNotIn("rpm_d_ride_mail", text)
            self.assertIn("sq_mail_van_chassis", text)
            switches = re.findall(r'"OnPressed" "(rpm_d_\w+),Teleport,', text)
            self.assertEqual(len(set(switches)), 6)
            for switch in switches:
                self.assertEqual(text.count(f'"targetname" "{switch}"'), 1)
            # Compare actual translations against the individual maps. A
            # duplicate probe can mask a missing one in a simple count.
            def probes(level, shift=(0, 0, 0)):
                for ent in level.entities:
                    kv = dict(PROPERTY.findall(ent))
                    if kv["classname"] == "env_cubemap":
                        yield tuple(v+s for v, s in zip(map(float, kv["origin"].split()), shift))

            expected = [pt for name, shift in SHIFT.items()
                        for pt in probes(MAPS["c27_"+name](), shift)]
            self.assertIn((381, -554, 18), expected)  # Shelter on West Station Square
            self.assertEqual(len(set(expected)), len(expected))
            self.assertCountEqual(probes(joined), expected)


if __name__ == "__main__":
    unittest.main()
