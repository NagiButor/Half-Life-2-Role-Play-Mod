from pathlib import Path
import struct
import unittest

from meridian_deploy import FIXED, safe_path


class StationMenuAssets(unittest.TestCase):
    def test_plates_have_matching_materials_and_install_paths(self):
        root = Path(__file__).resolve().parents[1]
        for name, w, h, stride, fmt in (("transfer", 2048, 1024, 3, 3),
                                        ("transfer_echo", 1024, 128, 4, 12)):
            texture = "vgui/hl2rpm/menu/" + name
            files = ["materials/" + texture + ext for ext in (".vmt", ".vtf")]
            self.assertTrue(set(files) <= FIXED)
            vmt, vtf = (safe_path(root, f) for f in files)
            self.assertIn(f'"$basetexture" "{texture}"', vmt.read_text(encoding="ascii"))
            with vtf.open("rb") as f:
                header = f.read(80)
            self.assertEqual(struct.unpack_from("<4sIIIHH", header),
                             (b"VTF\0", 7, 2, 80, w, h))
            self.assertEqual(struct.unpack_from("<IB", header, 52), (fmt, 1))
            flags = struct.unpack_from("<I", header, 20)[0]
            self.assertTrue(flags & 8)  # T clamps, S wraps only on moving type
            self.assertEqual(bool(flags & 4), stride == 3)
            self.assertEqual(vtf.stat().st_size, 80 + w*h*stride)

    def test_echo_seam_is_clear(self):
        root = Path(__file__).resolve().parents[1]
        pixels = (root / "materials/vgui/hl2rpm/menu/transfer_echo.vtf").read_bytes()[80:]
        alpha = pixels[3::4]
        self.assertGreater(max(alpha), 80)
        self.assertLessEqual(max(alpha[::1024] + alpha[1023::1024]), 1)
