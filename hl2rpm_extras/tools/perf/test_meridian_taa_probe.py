from io import BytesIO
from pathlib import Path
import tempfile
import unittest
from unittest.mock import patch

import numpy as np

import meridian_taa_probe as probe


class PairTests(unittest.TestCase):
    def test_neighbour_history_encodes_mixed_surfaces(self):
        sample = np.array([[0, -124, -151 / 32768, 1.625],
                           [-65504 / 32768, -2.5 / 32768, -2.5, 8192]], dtype=np.float16)
        np.testing.assert_array_equal(probe.history_z(sample), [[0, 124, 151, 1.625],
                                                                [65504, 2.5, 2.5, 8192]])

    def test_transient_sprite_is_not_a_hand_or_a_wire(self):
        sample = np.array([[-2.25, -2.5, 2.25, -1.75]], dtype=np.float16)
        np.testing.assert_array_equal(probe.history_z(sample), [[1e6, 2.5, 2.25, 57344]])

    def test_motion_payload_keeps_all_256_material_levels(self):
        # Mirror the UNORM16 path. Alpha uses 0/8/16 for static, rigid or
        # skeletal motion. RGB steps range from 1 to 127 per component.
        level = np.arange(256, dtype=np.float32)[:, None]
        direction = np.where(level < 128, np.float32(1), np.float32(-1))
        for bits in (np.array([0, 8, 16], dtype=np.float32), np.arange(1, 128, dtype=np.float32)):
            packed = level * 257 + direction * bits
            self.assertTrue(np.all((0 <= packed) & (packed <= 65535)))
            raw = np.rint(packed).astype(np.uint16).astype(np.float32) / 65535.
            decoded = np.floor(raw * 255 + .5)
            self.assertTrue(np.all(decoded == level))
            error = np.abs(np.abs(raw * 65535 - decoded * 257) - bits)
            self.assertLess(float(error.max()), .01)

    def test_raster_addresses(self):
        for axis, count in enumerate((1280, 720)):
            self.assertTrue(np.array_equal(probe.raster(axis, count, .4375),
                                           np.arange(probe.WINDOW[axis + 2])))
        self.assertEqual(list(probe.raster(0, 960, -.25)[:4]), [0, 1, 2, 2])
        self.assertEqual(list(probe.raster(1, 540, .25)[:4]), [0, 0, 1, 2])

    @staticmethod
    def raw(i, side, frame, dx=0.0, dy=0.0):
        w, h, x, y, width, height = ((1280, 720, *probe.WINDOW) if side
                                    else (960, 540, 324, 120, 288, 192))
        header = probe.HEADER.pack(1, side, i, frame, w, h, x, y, width, height, dx, dy, frame / 60.)
        return header + np.full((height, width, 4), .5, dtype="<f2").tobytes()

    def test_custom_hdr_window_preserves_alignment(self):
        with tempfile.TemporaryDirectory() as d:
            folder = Path(d)
            for side in (0, 1):
                w, h = ((1920, 1080) if side else (1440, 810))
                x, y, width, height = ((64, 80, 16, 20) if side else (48, 60, 12, 15))
                data = probe.HEADER.pack(4, side, 0, 8, w, h, x, y, width, height, 0, 1/6, .2)
                data += np.full((height, width, 4), .5, dtype="<f2").tobytes()
                (folder / f"pair04_{side}.f16").write_bytes(data)
            options = dict(display=(1920, 1080), window=(64, 80, 16, 20), count=1, check_phase=True)
            size, values = probe.read_pair(folder, 4, **options)
            self.assertEqual(size, (1440, 810))
            self.assertEqual(values.shape, (3, 1, 20, 16))
            np.testing.assert_allclose(values, .5)
            for invalid in ({"window": (64, 80, 17, 20)}, {"window": (60, 80, 16, 20)},
                            {"window": (1916, 80, 16, 20)}, {"count": 0}, {"count": 2},
                            {"display": (1280, 720)}):
                with self.assertRaises(ValueError):
                    probe.read_pair(folder, 4, **{**options, **invalid})

    def test_sky_wire_needs_steady_visible_resolve(self):
        import check_sky_edge as edge
        x = np.arange(400) + 748
        y = np.rint(86 + .294 * (x - 890)).astype(int) - 32
        fields = np.zeros((3, 48, 152, 400), dtype=np.float32)
        fields[:2] = .43
        for i in range(48):
            delta = (i % 2) * ((x >= 900) & (x <= 948))
            fields[0, i, y + delta, x-748] = .13
            fields[1, i, y, x-748] = .13
        self.assertEqual(edge.check(edge.measure(fields)), [])
        for failure in ("rejected", "clipped", "hidden", "unaltered"):
            broken = fields.copy()
            if failure == "rejected":
                broken[1] = broken[0]
            elif failure == "clipped":
                broken[2] = 65504
            elif failure == "hidden":
                broken[1] = .43
            else:
                broken[0] = broken[1]
            with self.subTest(failure=failure):
                self.assertTrue(edge.check(edge.measure(broken)))

    def test_bad_payload(self):
        raw = self.raw(0, 0, 12)
        for value in (raw[:10], raw[:-1], raw[:-2] + b"\x00\x7e", self.raw(0, 0, 12, np.inf)):
            with self.assertRaises(ValueError):
                probe.surface(BytesIO(value), 1, 0, 0)

    @patch.object(probe, "FRAME_COUNT", 2)
    def test_one_camera_phase_and_contiguous_game_frames(self):
        with tempfile.TemporaryDirectory() as t:
            root = Path(t)
            a, b = (root / f"pair01_{i}.f16" for i in (0, 1))
            a.write_bytes(self.raw(0, 0, 8) + self.raw(1, 0, 9))
            clean = self.raw(0, 1, 8) + self.raw(1, 1, 9)
            b.write_bytes(clean)
            size, values = probe.read_pair(root, 1)
            self.assertEqual(size, (960, 540))
            np.testing.assert_allclose(values[:2], .5)
            for changed in (clean + b"x", self.raw(0, 1, 8) + self.raw(1, 1, 9, .125),
                            self.raw(0, 1, 8) + self.raw(1, 1, 10)):
                b.write_bytes(changed)
                with self.assertRaises(ValueError):
                    probe.read_pair(root, 1)
            a.write_bytes(self.raw(0, 0, 8) + self.raw(1, 0, 10))
            with self.assertRaises(ValueError):
                probe.read_pair(root, 1)

    def test_halton_origin_and_wrap(self):
        np.testing.assert_allclose(probe.sample_offset(0), (0., 1. / 6))
        np.testing.assert_allclose(probe.sample_offset(15), (-.46875, -5. / 54))
        self.assertEqual(probe.sample_offset(16), probe.sample_offset(0))
        self.assertEqual(len({probe.sample_offset(i) for i in range(16)}), 16)

    @patch.object(probe, "FRAME_COUNT", 2)
    def test_consistent_pairs_cannot_start_one_phase_late(self):
        with tempfile.TemporaryDirectory() as t:
            root = Path(t)
            for shift in (0, 1):
                for side in (0, 1):
                    (root / f"pair01_{side}.f16").write_bytes(b"".join(
                        self.raw(i, side, 84 + i, *probe.sample_offset(i + shift)) for i in range(2)))
                if shift:
                    with self.assertRaisesRegex(ValueError, "jitter phase"):
                        probe.read_pair(root, 1, check_phase=True)
                    probe.read_pair(root, 1)  # keep old captures readable
                else:
                    probe.read_pair(root, 1, check_phase=True)

    def test_validate_the_requested_movement_and_resolution(self):
        log = "".join(f"Pose probe cheer1 index 9\n[taa-pair] submitted 116 frames for slot {n}\n"
                      for n in range(1, 5))
        with patch.object(probe, "read_pair", return_value=((960, 540), (1, 2, 3))), \
             patch.object(probe, "measure", return_value={}):
            root = Path("unused")
            self.assertEqual(len(probe.assess_run(root, log, "960m")), 4)
            for bad in (log + log, log.replace("slot 4", "slot 3"), log.replace("cheer1", "unknown")):
                with self.assertRaises(RuntimeError):
                    probe.assess_run(root, bad, "960m")
            with self.assertRaises(RuntimeError):
                probe.assess_run(root, log, "native")

    def test_gesture_rain_requires_real_live_layer_in_that_take(self):
        route = probe.rain_route("sv_weather partlycloudy 0;r_deferred_aa 4;")
        self.assertIn("sv_weather rain 0;", route)
        self.assertTrue(route.endswith("r_deferred_aa 4;"))
        with self.assertRaises(ValueError):
            probe.rain_route(route)
        prefix = "BENCH_pair1\n"
        sample = "[precip-live] frame=87 layer=hl2rpm_rain cp3=0.70 active=984\n"
        end = "[taa-pair] submitted 116 frames for slot 1\n"
        self.assertEqual(probe.rain_population(prefix + sample + end, 1)["minimum"], 984)
        for log in (prefix + end + sample, sample + prefix + end,
                    prefix + sample.replace("984", "0") + end,
                    prefix + sample.replace("_rain ", "_rain_storm ") + end):
            with self.assertRaisesRegex(RuntimeError, "live rain"):
                probe.rain_population(log, 1)

    def test_neither_edge_leaks_into_the_other_band(self):
        body = np.zeros((72, 88, 190), dtype=bool)
        for i in range(len(body)):
            x = 27 + 6 * (i % 16)
            body[i, 16:77, x:x + 26] = True
        current = np.where(body, .025, .8)
        near = probe.expand(body, 1)
        depth = np.where(near, -125 / 32768., 0.)
        masks = probe.bands(current, depth)
        wet = np.where(body, .025, .26)
        self.assertFalse(probe.bands(wet, depth)["exposed"].any())
        changed = wet.copy()
        changed[18:24] = .08  # Unclassified glare in only the second take.
        trial = changed.copy()
        trial[18:24] = .9
        before = (wet, wet, depth)
        after = (changed, trial, depth)
        for pair in probe.compare_registered(before, after, rain=True).values():
            self.assertLess(pair["before"]["samples"], pair["union"])
            self.assertEqual(pair["before"], pair["after"])
        with self.assertRaises(ValueError):
            probe.compare_registered(before, after, rain=False)
        with self.assertRaises(ValueError):
            probe.compare_registered(before, (changed[:-1], trial, depth), rain=True)
        for key, band in probe.bands(wet, depth, rain=True).items():
            np.testing.assert_array_equal(masks[key], band)
        self.assertFalse(np.any(np.sum(list(masks.values()), axis=0) > 1))
        for z in (depth, np.where(near, -125., 0.), np.where(near, 125., 0.)):
            self.assertEqual(probe.measure(current, current, z)["exposed"]["percent"], 0)
        for name, mask in masks.items():
            trial = current.copy()
            trial[mask] = .02 if "bright" in name or name == "exposed" else .8
            scores = probe.measure(current, trial, depth)
            for key, band in scores.items():
                self.assertEqual(band["percent"], 100 if key == name else 0)
        with self.assertRaises(ValueError):
            probe.measure(current, current, np.zeros_like(current))


if __name__ == "__main__":
    unittest.main()
