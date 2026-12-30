"""The optional local cabin overlay never imports a rig or clobbers a skin."""
from pathlib import Path
import struct
import tempfile
import unittest

import motor_cabin as cabin


def rig():
    # Only the offsets and string tables that the overlay reader consumes.
    data = bytearray(640)
    struct.pack_into("<4sI", data, 0, b"IDST", 48)
    struct.pack_into("<4I", data, 204, 3, 224, 1, 420)
    for index, name in enumerate((b"glass", b"apc01interior", b"apc01blue")):
        pos, text = 224+64*index, 432+32*index
        struct.pack_into("<I", data, pos, text-pos)
        data[text:text+len(name)] = name
    struct.pack_into("<I", data, 420, 576)
    struct.pack_into("22s", data, 576, b"models\\combine_apc\\")
    return data


class CabinTest(unittest.TestCase):
    def setUp(self):
        temp = tempfile.TemporaryDirectory()
        self.addCleanup(temp.cleanup)
        self.mod = Path(temp.name) / "local"
        self.source = self.mod / "models" / "combine_apc.mdl"
        self.source.parent.mkdir(parents=True)
        self.source.write_bytes(rig())
        self.overlay = Path(temp.name) / "overlay"

    def test_reject_unrelated_or_truncated_rig(self):
        data = rig()
        self.assertTrue(cabin.fits(data))
        for n in (0, 4, 217, 325, 450, 579, 593):
            self.assertFalse(cabin.fits(data[:n]), n)
        for offset,value in ((0,0), (4,49), (204,2), (208,2**32-4), (216,638), (420,640), (464,11)):
            bad = data.copy()
            struct.pack_into("<I", bad, offset, value)
            self.assertFalse(cabin.fits(bad), offset)
        self.source.write_bytes(data[:428])
        with self.assertRaises(ValueError):
            cabin.build(self.source, self.overlay)
        self.assertFalse(self.overlay.exists())

    def test_keep_each_existing_half(self):
        for root in (self.mod, self.overlay):
            for ext in (".vmt", ".vtf"):
                old = root / (cabin.TARGET+ext)
                old.parent.mkdir(parents=True, exist_ok=True)
                old.write_bytes(b"original")
                with self.assertRaises(FileExistsError):
                    cabin.build(self.source, self.overlay)
                self.assertEqual(old.read_bytes(), b"original")
                self.assertEqual(list(old.parent.iterdir()), [old])
                old.unlink()

    def test_complete_dxt5_mips_and_matching_path(self):
        vmt, vtf = cabin.build(self.source, self.overlay)
        self.assertEqual(vtf, self.overlay / (cabin.TARGET+".vtf"))
        self.assertIn('"$basetexture" "models/combine_apc/apc01interior"', vmt.read_text())
        d = vtf.read_bytes()
        self.assertEqual(struct.unpack_from("<4sIIIHH", d), (b"VTF\0", 7, 2, 80, 1024, 1024))
        self.assertEqual(struct.unpack_from("<iBiBB", d, 52), (15, 11, 13, 16, 16))
        self.assertEqual(len(d), 80 + 128 + sum(max(4, 1 << i)**2 for i in range(11)))
        self.assertEqual(self.source.read_bytes(), rig())
        self.assertEqual(set(vtf.parent.iterdir()), {vtf, vmt})
