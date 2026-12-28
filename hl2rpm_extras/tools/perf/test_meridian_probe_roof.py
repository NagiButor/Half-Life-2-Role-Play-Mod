"""Regression coverage for the exterior/interior PCC log check."""
import unittest
from meridian_probe_roof import shelter


def capture(street_on_exit=True):
    positions = [("under", 2), ("from_bridge", 3 if street_on_exit else 2),
                 ("from_street", 3), ("return", 2), ("night", 2),
                 ("night_bridge", 3), ("night_same", 3)]
    log = ""
    for name, probe in positions:
        log += (f"BENCH_{name} \n"
                f'[tour] step 3 "setpos ...;echo BENCH_{name}": 7 ms avg\n'
                f"[deferred] PCC mode=2, probe={probe}/5, source=maps/cube, second=maps/cube, "
                "blend=0.125, previous=0, weight=1.000, timed=1, requested=2\n"
                f"[deferred] origin=({probe} -812 33) bounds=...\n")
    return log + "BENCH_end\n"


class TestShelter(unittest.TestCase):
    def test_label_precedes_sample_and_quoted_steps_are_ignored(self):
        self.assertEqual(shelter(capture())["under"], (2, -812, 33))

    def test_reject_history_dependence(self):
        with self.assertRaisesRegex(ValueError, "Route"):
            shelter(capture(False))

    def test_reject_incomplete_unsettled_and_missing_lighting(self):
        for change in (("BENCH_end", ""), ("weight=1.000", "weight=0.932"),
                       ("timed=1", "timed=0"), ("origin=(2", "origin=(3")):
            with self.subTest(change=change), self.assertRaises(ValueError):
                shelter(capture().replace(*change))
