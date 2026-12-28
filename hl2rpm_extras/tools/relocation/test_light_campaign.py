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
