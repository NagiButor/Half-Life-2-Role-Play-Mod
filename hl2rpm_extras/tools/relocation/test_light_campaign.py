"""Baking must not change the map or accept VBSP placeholder skies."""

import io
import json
from pathlib import Path
import struct
import tempfile
import unittest
import zipfile

from light_campaign import Map, check_log, validate_cube, meridian, sha


def vtf(hdr=True, light=.25):
    header = bytearray(96)
    struct.pack_into("<4sIIIHHIHH", header, 0, b"VTF\0", 7, 4, 96, 32, 32, 0x4000, 1, 0)
    struct.pack_into("<IB", header, 52, 24 if hdr else 13, 6)
    if hdr:
        return bytes(header) + struct.pack("<eeee", light, light, light, 1) * (1365*7)
    return bytes(header) + struct.pack("<HHI", 0x07e0 if light else 0, 0, 0) * (87*7)


def bsp(directory, filename, textures, entity=b"station", ldr=b"light"):
    header = bytearray(1036)
    header[:8] = b"VBSP\x14\x00\x00\x00"
    package = io.BytesIO()
    with zipfile.ZipFile(package, "w") as archive:
        for name, data in textures.items():
            archive.writestr("materials/maps/c27_station/" + name, data)
    samples = b"".join(struct.pack("<iiiBxxx", x, 2, 3, 0) for x in (1, -9))
    for i, val in ((0, entity), (8, ldr), (42, samples), (53, b"hdr"), (40, package.getvalue())):
        struct.pack_into("<II", header, 8 + i*16, len(header), len(val))
        header += val
    path = Path(directory) / filename / "c27_station.bsp"
    path.parent.mkdir()
    path.write_bytes(header)
    return path


class ProbeTests(unittest.TestCase):
    def test_deferred_route_keeps_presence_and_all_five_hours(self):
        import light_campaign as light
        points = [(14, -5, 32), (-7, 71, 241)]
        tour = light.deferred_route(points)
        steps = meridian.steps(tour)
        self.assertEqual(len(steps), 1+5*(1+len(points)))
        self.assertIn("r_deferred_ibl_local_cubemap 0", steps[0][1])
        self.assertIn("mat_queue_mode 0", steps[0][1])
        self.assertIn("r_deferred_aa 0", steps[0][1])
        self.assertIn("r_drawothermodels 0", steps[0][1])
        self.assertIn("r_weather_cloud_cache 1", steps[0][1])
        self.assertIn("r_weather_cloud_temporal 0", steps[0][1])
        self.assertIn("setpos 14 -5 0;", steps[2][1])
        self.assertIn("r_deferred_capture_probe 14 -5 32 0", steps[2][1])
        low = light.deferred_route([(33, 326, 55), (290, 72, 58)])
        self.assertIn("setpos 33 326 23;", low)
        self.assertIn("setpos 290 72 26;", low)
        self.assertIn("r_deferred_capture_probe -7 71 241 0", steps[3][1])
        self.assertIn("sv_weather overcast 0;sv_timecycle_set_time 12", steps[-3][1])
        self.assertIn("r_deferred_capture_probe -7 71 241 4", steps[-1][1])
        for bad in ([], points*2):
            with self.assertRaises(ValueError):
                light.deferred_route(bad)

    def test_capture_requires_success_for_each_face_set_at_the_right_slot(self):
        import light_campaign as light
        points = [(-71, 52, -8)]
        done = [f"[pcc-bake] saved -71 52 -8 slot {n} samples 9" for n in range(5)]
        light.check_deferred_captures("\n".join(done), points)
        for bad in (done[:4], done+[done[1]], done[:4]+[done[1]],
                    [k.replace("samples 9", "samples 1") for k in done],
                    [k.replace("saved", "failed") for k in done]):
            with self.assertRaises(ValueError):
                light.check_deferred_captures("\n".join(bad), points)

    def test_isolated_bake_rejects_inherited_map_files_and_paused_clock(self):
        import light_campaign as light
        sync = "[HL2RPM Forward+ PCC] Synced 6 env_cubemap probes (6 have baked ToD cubemaps)."
        clean = sync.replace("(6 have", "(0 have")
        shots = "\n".join(f"[pcc-bake] saved 1 2 3 slot {n} samples 9" for n in range(5))
        light.check_deferred_captures(clean + "\n" + shots, [(1, 2, 3)])
        with self.assertRaisesRegex(ValueError, "pre-existing"):
            light.check_deferred_captures(sync + "\n" + shots, [(1, 2, 3)])
        with self.assertRaisesRegex(ValueError, "pre-existing"):
            check_log(clean + "\n" + sync, 0, 6)
        with self.assertRaisesRegex(ValueError, "GI cache"):
            light.check_bake_sources("[GI] BSP identity mismatch for 'maps/fpgi/c27_station.fpgi'")
        with self.assertRaisesRegex(ValueError, "clock"):
            light.check_deferred_captures("[pcc-bake] Wrong time for slot 0.", [(1, 2, 3)])

    def test_published_slots_come_from_the_current_capture(self):
        import light_campaign as light
        from unittest.mock import patch
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            level = Map(bsp(tmp, "source", {}))
            work = root / "run"
            out = root / "out"
            files = meridian.timed_paths(level.path)
            for idx, rel in enumerate(files):
                p = work / "hl2rpm" / rel
                p.parent.mkdir(parents=True, exist_ok=True)
                p.write_bytes(bytes([idx]))
            with patch.object(light, "validate_cube", return_value=[.5]*6) as validate:
                result = light.store_probes(out, level, work, "deferred")
            self.assertEqual(result["renderer"], "deferred")
            self.assertEqual(validate.call_count, len(files))
            for idx, rel in enumerate(files):
                self.assertEqual((out / rel).read_bytes(), bytes([idx]))
                self.assertEqual(result["textures"][rel.as_posix()]["sha256"], sha(bytes([idx])))

    def test_refresh_keeps_graph_and_gi_but_never_inherits_old_slots(self):
        import refresh_probes as refresh
        from unittest.mock import patch
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            raw = bsp(root, "source", {})
            prev = root / "old"
            cell = prev / raw.stem
            cell.mkdir(parents=True)
            packed = bsp(cell, "maps", {"extra.txt": b"packed"})
            cache = cell / "maps/fpgi/c27_station.fpgi"
            graph = cell / "run/hl2rpm/maps/graphs/c27_station.ain"
            slot = cell / "materials/old.vtf"
            for path in (cache, graph, slot):
                path.parent.mkdir(parents=True)
                path.write_bytes(path.name.encode())
            report = {"input": sha(raw.read_bytes()), "sha256_bsp": sha(packed.read_bytes()),
                      "gi": {"sha256": sha(cache.read_bytes())}, "timed": {"run": "old"}}
            (cell / "lighting.json").write_text(json.dumps(report), encoding="ascii")
            files = {Path("maps") / p.name: p for p in (packed, cache, graph)}
            files[Path("materials/old.vtf")] = slot
            out = root / "new"
            with patch.object(refresh, "campaign_map", return_value=files) as verify, \
                    patch.object(refresh, "deferred_capture", return_value={"run": "new"}) as capture:
                result = refresh.refresh(raw, prev, out, root, root)
                self.assertEqual(verify.call_count, 2)
                self.assertEqual(capture.call_count, 1)
                self.assertEqual(result["timed"]["run"], "new")
                for path in (packed, cache, graph):
                    self.assertEqual((out / path.relative_to(prev)).read_bytes(), path.read_bytes())
                self.assertFalse((out / slot.relative_to(prev)).exists())
                with self.assertRaises(FileExistsError):
                    refresh.refresh(raw, prev, out, root, root)
                raw.write_bytes(b"changed geometry")
                with self.assertRaisesRegex(ValueError, "Unpacked BSP"):
                    refresh.refresh(raw, prev, root / "wrong", root, root)
                self.assertEqual(capture.call_count, 1)

    def test_faces(self):
        for hdr in (False, True):
            payload = vtf(hdr)
            self.assertEqual(validate_cube(payload, 32, hdr, "c"), [.25 if hdr else 1.]*6)
            for invalid in (payload[:72], payload[:-8], vtf(hdr, 0)):
                with self.assertRaises(ValueError):
                    validate_cube(invalid, 32, hdr, "c")
            with self.assertRaises(ValueError):
                validate_cube(payload, 32, not hdr, "c")
            with self.assertRaises(ValueError):
                validate_cube(payload, 64, hdr, "c")
        with self.assertRaisesRegex(ValueError, "Non-finite"):
            validate_cube(vtf(light=float("nan")), 32, True, "c")

    def test_timed_table_is_bound_to_map_and_gi(self):
        with tempfile.TemporaryDirectory() as tmp:
            out = Path(tmp)
            level = bsp(tmp, "lit", {})
            gi = out / "c27_station.fpgi"
            gi.write_bytes(b"test only")
            paths = meridian.timed_paths(level)
            self.assertEqual(len(paths), 10)
            self.assertEqual(paths[-1].as_posix(), "materials/maps/c27_station/fplus_tod/c-9_2_3_t4.vtf")
            report = out / "lighting.json"
            rows = {}
            state = dict(map=level.stem, sha256_bsp=sha(level.read_bytes()), gi=dict(sha256=sha(gi.read_bytes())),
                         timed=dict(textures=rows))
            for i, path in enumerate(paths):
                payload = str(i).encode()
                (out/path).parent.mkdir(parents=True, exist_ok=True)
                (out/path).write_bytes(payload)
                rows[path.as_posix()] = dict(sha256=sha(payload))
            report.write_text(json.dumps(state))
            self.assertEqual(meridian.checked_timed(out, level, gi), {p: out/p for p in paths})
            gi.write_bytes(b"different")
            with self.assertRaisesRegex(ValueError, "Mismatched"):
                meridian.checked_timed(out, level, gi)
            gi.write_bytes(b"test only")
            with self.assertRaisesRegex(ValueError, "Mismatched"):
                meridian.checked_timed(out, bsp(tmp, "edited", {}, entity=b"changed"), gi)
            (out/paths[-1]).write_bytes(b"changed")
            with self.assertRaisesRegex(ValueError, "Changed cubemap"):
                meridian.checked_timed(out, level, gi)
            rows.pop(paths[-1].as_posix())
            report.write_text(json.dumps(state))
            with self.assertRaisesRegex(ValueError, "Incomplete"):
                meridian.checked_timed(out, level, gi)

    def test_missing_or_repeated(self):
        a = vtf()
        b = vtf(light=1.)
        with tempfile.TemporaryDirectory() as tmp:
            textures = {"cubemapdefault.hdr.vtf": a, "c1_2_3.hdr.vtf": a, "c-9_2_3.hdr.vtf": b}
            default = Map(bsp(tmp, "sky", textures))
            with self.assertRaisesRegex(ValueError, "default"):
                default.verify(".hdr.vtf")
            with self.assertRaisesRegex(ValueError, "Missing"):
                default.verify(".vtf")
            textures["c1_2_3.hdr.vtf"] = b
            with self.assertRaisesRegex(ValueError, "Duplicate"):
                Map(bsp(tmp, "duplicates", textures)).verify(".hdr.vtf")
            textures["c1_2_3.hdr.vtf"] = vtf(light=.1)
            built = Map(bsp(tmp, "captured", textures))
            self.assertEqual(len(built.verify(".hdr.vtf")), 2)
            built.check_update(default, ".hdr.vtf")

    def test_geometry_and_packed_files(self):
        with tempfile.TemporaryDirectory() as tmp:
            before = Map(bsp(tmp, "before", {"exit.vmt": b"sign", "c1_2_3.vtf": vtf(False)}))
            changed = Map(bsp(tmp, "other", {}, entity=b"luggage"))
            with self.assertRaisesRegex(ValueError, "outside"):
                changed.check_update(before, ".hdr.vtf")
            for i, textures in enumerate(({"exit.vmt": b"sign"}, {"exit.vmt": b"bad", "c1_2_3.vtf": vtf(False)})):
                with self.assertRaisesRegex(ValueError, "Capture changed"):
                    Map(bsp(tmp, str(i), textures)).check_update(before, ".hdr.vtf")
            with self.assertRaisesRegex(ValueError, "quality final"):
                Map(bsp(tmp, "draft", {}, ldr=b""))

    def test_unexpected_hdr_or_partial_bounce(self):
        log = '"mat_hdr_level" = "0" ( def. "2" )\nbounce: 1/1 sample: 1/2\nbounce: 1/1 sample: 2/2\n'
        check_log(log, 0, 2)
        with self.assertRaises(ValueError):
            check_log(log, 2, 2)
        with self.assertRaises(ValueError):
            check_log(log.replace("2/2", "1/2"), 0, 2)


if __name__ == "__main__":
    unittest.main()
