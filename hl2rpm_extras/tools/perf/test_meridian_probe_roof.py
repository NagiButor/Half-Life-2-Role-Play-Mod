"""Regression coverage for the exterior/interior PCC log check."""
import unittest
from meridian_probe_roof import shelter, check_handoffs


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


class TestHandoffs(unittest.TestCase):
    def test_unmounted_map_patch_is_not_reloaded_even_with_correct_counts(self):
        draft = ("[deferred] c27_road: VRAD hybrid, 0 of 17 cubemap probes have textures\n"
                 "Synced 17 env_cubemap probes (0 have baked ToD cubemaps).\n")
        trip = draft + draft.replace("road", "industrial")
        self.assertEqual(check_handoffs(trip, mounts_only=True), ["c27_road", "c27_industrial"])
        with self.assertRaisesRegex(ValueError, "baked"):
            check_handoffs(trip)
        with self.assertRaisesRegex(ValueError, "registered"):
            check_handoffs(trip.replace("Synced 17", "Synced 19"), mounts_only=True)
        for path in ("maps/c27_road/effects/combineshield/comshieldwall_11908_-2493_665",
                     r"Materials\Maps\C27_ROAD\Glass\StoreFront"):
            error = f"CMaterial::PrecacheVars: error loading vmt file for {path}\n"
            for draft_only in (True, False):
                with self.subTest(path=path, draft_only=draft_only), self.assertRaisesRegex(
                        ValueError, "Missing BSP material"):
                    check_handoffs(trip+error, mounts_only=draft_only)

    def test_detect_stale_coordinate_and_queued_texture(self):
        a = ("[deferred] c27_square: VRAD hybrid, 5 of 5 cubemap probes have textures\n"
             "Synced 5 env_cubemap probes (5 have baked ToD cubemaps).\n"
             "[probe-view] f4 combined=1 first=maps/c27_square/fplus_tod/c1_2_3_t4 second=-\n")
        b = a.replace("square", "station")
        self.assertEqual(check_handoffs(a+b+a), ["c27_square", "c27_station", "c27_square"])
        for bad in (a, a+b.replace("Synced 5", "Synced 10"),
                    a+b.replace("second=-", "second=maps/c27_square/fplus_tod/c0_7_3_t4")):
            with self.subTest(bad=bad), self.assertRaises(ValueError):
                check_handoffs(bad)
