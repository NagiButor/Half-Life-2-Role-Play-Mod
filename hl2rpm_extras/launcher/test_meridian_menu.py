from pathlib import Path
import struct
import unittest

from meridian_deploy import FIXED, safe_path


class RelocationMenuAssets(unittest.TestCase):
    def test_wall_is_an_asset_reference(self):
        root = Path(__file__).resolve().parents[1]
        key = "materials/vgui/hl2rpm/menu/wall.vmt"
        self.assertIn(key, FIXED)
        wall = safe_path(root, key).read_text(encoding="ascii")
        self.assertIn('"$basetexture" "plaster/plasterwall009d"', wall)
        self.assertNotIn("materials/vgui/hl2rpm/menu/transfer.vtf", FIXED)

    def test_type_material_and_install_paths(self):
        root = Path(__file__).resolve().parents[1]
        texture = "vgui/hl2rpm/menu/transfer_echo"
        files = ["materials/" + texture + ext for ext in (".vmt", ".vtf")]
        self.assertTrue(set(files) <= FIXED)
        vmt, vtf = (safe_path(root, f) for f in files)
        self.assertIn(f'"$basetexture" "{texture}"', vmt.read_text(encoding="ascii"))
        with vtf.open("rb") as f:
            header = f.read(80)
        self.assertEqual(struct.unpack_from("<4sIIIHH", header),
                         (b"VTF\0", 7, 2, 80, 1024, 128))
        self.assertEqual(struct.unpack_from("<IB", header, 52), (12, 1))
        flags = struct.unpack_from("<I", header, 20)[0]
        self.assertTrue(flags & 8)
        self.assertFalse(flags & 4)
        self.assertEqual(vtf.stat().st_size, 80 + 1024*128*4)

    def test_echo_seam_is_clear(self):
        root = Path(__file__).resolve().parents[1]
        pixels = (root / "materials/vgui/hl2rpm/menu/transfer_echo.vtf").read_bytes()[80:]
        alpha = pixels[3::4]
        self.assertGreater(max(alpha), 80)
        self.assertLessEqual(max(alpha[::1024] + alpha[1023::1024]), 1)
