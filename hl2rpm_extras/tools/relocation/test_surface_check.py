"""Small, measured cases for the BSP and geometry review utilities."""
from hashlib import sha256
import json
import math
from pathlib import Path
import struct
from tempfile import TemporaryDirectory
import unittest
from importlib.util import find_spec

from surface_check import Face, Map, audit, audit_files, slivers


class BakedSamples(unittest.TestCase):
    def test_collapsed_winding_with_long_edges(self):
        def test_strip(i, width, reverse=False):
            verts = [(6000+x, -478, (x*4/7)+z)
                     for x, z in ((0, 0), (14, 0), (36, 0), (36, width), (14, width), (0, width))]
            return Face(i, "world", "stringer", (0, -1, 0), 478, verts[::-1] if reverse else verts, (), ())
        bad = slivers([test_strip(1, .0003), test_strip(2, .5), test_strip(3, 0, True)])
        self.assertEqual([entry["face"][0] for entry in bad], [1, 3])
        self.assertAlmostEqual(bad[0]["area"], .0108)

    def test_flat_and_bump_lighting(self):
        m = Map.__new__(Map)
        m.path = "synthetic.bsp"
        header = bytearray(56)
        struct.pack_into("<i", header, 20, 4)
        struct.pack_into("<ii", header, 36, 1, 0)
        m.read = {58: b"", 7: header, 53: (b"pad!" + bytes([1, 2, 32, 254, 0, 0, 0, 1])
                                             + bytes([255])*24)}.__getitem__
        self.assertEqual(list(m.irradiance(0)), [8., 0.])
        struct.pack_into("<i", header, 20, -1)
        self.assertEqual(list(m.irradiance(0)), [])
        struct.pack_into("<i", header, 20, 33)
        with self.assertRaises(ValueError):
            list(m.irradiance(0))

    def test_cannot_read_past_lump(self):
        with TemporaryDirectory() as directory:
            file = Path(directory)/"bad.bsp"
            data = bytearray(1036)
            struct.pack_into("<4siii", data, 0, b"VBSP", 20, 1032, 29)
            file.write_bytes(data)
            with self.assertRaisesRegex(ValueError, "invalid or compressed"):
                Map(file)


    def test_cannot_confuse_two_revisions(self):
        with TemporaryDirectory() as d:
            base = Path(d)
            name = "c27_station.bsp"
            with self.assertRaisesRegex(ValueError, "overwrite"):
                audit_files([base/name, base/"other"/name.upper()], base/"reports")
            with self.assertRaisesRegex(ValueError, "No City"):
                audit_files([base], base/"reports")
            for gap in (float("nan"), -1):
                with self.assertRaisesRegex(ValueError, "tolerance"):
                    audit_files([base/name], base/"reports", gap=gap)
            self.assertFalse((base/"reports").exists())


@unittest.skipUnless(find_spec("shapely"), "Run with the map audit interpreter (Shapely 2)")
class PackagedMaps(unittest.TestCase):
    def test_report_tracks_exact_bytes_and_real_lump(self):
        with TemporaryDirectory() as d:
            base = Path(d)
            data = bytearray(1036)
            struct.pack_into("<4si", data, 0, b"VBSP", 20)
            source = base/"c27_parcels.bsp"
            source.write_bytes(data)
            p, q = audit_files([base], base/"maps", both=True)
            a, b = (json.loads(path.read_text()) for path in (p, q))
            self.assertEqual((p.parent.name, q.parent.name), ("hdr", "ldr"))
            self.assertEqual((a["face_lump"], b["face_lump"]), (7, 7))
            self.assertEqual(a["bsp_sha256"], b["bsp_sha256"])
            self.assertEqual(a["bsp_sha256"], sha256(data).hexdigest())
            # An unused HDR face record suffices to give the map two streams.
            struct.pack_into("<ii", data, 8+58*16, len(data), 56)
            data.extend(bytes(56))
            source.write_bytes(data)
            p, q = audit_files([base], base/"maps", both=True)
            new = json.loads(p.read_text())
            self.assertEqual(new["face_lump"], 58)
            self.assertNotEqual(a["bsp_sha256"], new["bsp_sha256"])
            self.assertEqual(new["bsp_sha256"], sha256(data).hexdigest())
            self.assertEqual(json.loads(q.read_text())["face_lump"], 7)
            # The original single-mode command keeps its flat output layout.
            x, = audit_files([source], base/"flat", ldr=True)
            self.assertEqual(x, base/"flat"/"c27_parcels.json")


@unittest.skipUnless(find_spec("shapely"), "Run with the map audit interpreter (Shapely 2)")
class ProjectedFaces(unittest.TestCase):
    @staticmethod
    def wall(n, left, right, north=0, shift=0, scale=1, mat="brick"):
        return Face(n, "world", mat, (0, -1, 0), -north,
                    [(x, north, z) for x, z in ((left, 0), (left, 32), (right, 32), (right, 0))],
                    (scale, 0, 0, shift, 0, 0, -1, 0), (128, 128))

    def test_overlap_near_and_backface(self):
        a = self.wall(1, -16, 16)
        b = self.wall(2, 8, 20, mat="plinth")
        row, = audit([a, b])
        self.assertEqual((row["kind"], row["measure"], row["at"]), ("overlap", 256., [12., 0., 16.]))
        self.assertEqual(audit([a, self.wall(3, 8, 20, -.125)])[0]["kind"], "near")
        self.assertFalse(audit([a, self.wall(3, 8, 20, 1)]))
        b.normal = (0, 1, 0)
        self.assertFalse(audit([a, b]))

    def test_seams_use_period_and_intermediate_samples(self):
        a = self.wall(1, -32, 0)
        self.assertFalse(audit([a, self.wall(2, 0, 32, shift=128)]))
        seam, = audit([a, self.wall(3, 0, 32, shift=4)])
        self.assertEqual((seam["kind"], seam["pixels"]), ("uv", 4.))
        b = self.wall(4, 0, 32)
        # Different scales still meet on the same texture row at both ends.
        b.uv = (*b.uv[:6], -5, 0)
        self.assertEqual(audit([a, b])[0]["kind"], "uv")

    def test_sloped_area_is_in_world_units(self):
        a = self.wall(1, -16, 16)
        b = self.wall(2, 0, 32)
        for f in (a, b):
            f.normal = (0, -math.sqrt(.5), math.sqrt(.5))
            f.verts = [(x, z, z) for x, _, z in f.verts]
        item, = audit([a, b])
        self.assertAlmostEqual(item["measure"], 512*math.sqrt(2), places=3)
        self.assertEqual(item["at"], [8., 16., 16.])
