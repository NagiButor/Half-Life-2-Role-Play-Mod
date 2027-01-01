"""Terrain conversion without installed Source assets."""

import argparse
import sys
import tempfile
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
try:
    import pbr_convert as pbr
except ModuleNotFoundError as exc:
    if exc.name not in ("PIL", "numpy"):
        raise
    raise unittest.SkipTest("PBR generation requires numpy and Pillow") from exc


class Source:
    def __init__(self, files):
        self.files = files

    def read_bytes(self, name):
        return self.files.get(name)

    def list_matching(self, prefix, ext):
        return [n for n in self.files if n.startswith(prefix) and n.endswith(ext)]


class Layers(unittest.TestCase):
    def test_blend(self):
        vmt = rb'''"WorldVertexTransition" {
           // $basetexture "wrong"
           "$BaseTexture2" "Nature\Grass 02.vtf"
           "Proxies" { "AnimatedTexture" { "$basetexture" "ignore" } }
           $basetexture nature/stone
        }'''
        self.assertEqual(pbr.extract_vmt_layers(vmt), (["nature/stone", "nature/grass 02"], False))
        self.assertEqual(pbr.extract_vmt_basetexture(vmt), ("nature/stone", False))
        resolver = Source({"materials/test.vmt": vmt, "materials/copy.vmt": vmt})
        self.assertEqual(pbr.extract_prefix_basetextures(["test", "copy"], resolver),
                         ["nature/stone", "nature/grass 02"])

    def test_include(self):
        resolver = Source({
            "materials/soil.vmt": b"WorldVertexTransition { $basetexture dirt $basetexture2 rock }",
            "materials/loop.vmt": b"Patch { include materials/loop.vmt }",
        })
        patch = (b"patch { include materials/soil.vmt replace { $basetexture2 sand } "
                 b"insert { $basetexture ignored } }")
        self.assertEqual(pbr.extract_vmt_layers(patch, resolver)[0], ["dirt", "sand"])
        self.assertEqual(pbr.extract_vmt_layers(resolver.files["materials/loop.vmt"], resolver)[0], [])

    def test_exclusions(self):
        def inputs(flags):
            return pbr.extract_vmt_layers(b"LightmappedGeneric { $basetexture a $basetexture2 b " + flags + b" }")
        self.assertEqual(inputs(b"$nocull 1"), (["a"], False))
        self.assertEqual(inputs(b"$alphatest 1"), (["a"], True))
        for flags in (b"$translucent 1", b"$additive 1", b"$decal 1", b"$multiblend 1"):
            self.assertEqual(inputs(flags), ([], False))
        self.assertEqual(pbr.extract_vmt_layers(b"Water { $basetexture a }")[0], [])
        self.assertIsNone(pbr.texture_name("../outside"))
        self.assertIsNone(pbr.texture_name("D:/outside.vtf"))
        self.assertEqual(pbr.texture_name("materials/nature/a.vtf"), "nature/a")

    def test_material_table(self):
        with tempfile.TemporaryDirectory() as folder:
            file = Path(folder) / "layers.tsv"
            file.write_text("base\tmrao\tbase2\tmrao2\nstone\ta\tgrass\t\n"
                            "one\t\t\t\nconcrete\t\tbrick\tb\n", encoding="utf-8-sig")
            self.assertEqual(list(pbr.catalog_gaps(file)), ["grass", "concrete"])
            file.write_text("base\tmrao\n", encoding="utf-8")
            with self.assertRaises(ValueError):
                list(pbr.catalog_gaps(file))

    def test_dry_roof_and_glazed_tile(self):
        for name in ("tile/tileroof004a", "TILE\\TILEROOF003B", "models/roof/colmap-tileroof_1k"):
            self.assertEqual(pbr.classify_category(name)[0], "roof_tile")
        for name in ("metal/metalroof004a", "tile/tileroof004a_glass", "tile/tileroofvent", "tile/tilefloor001a"):
            self.assertNotEqual(pbr.classify_category(name)[0], "roof_tile")
        tex = pbr.np.full((64, 64, 4), [174, 94, 71, 255], dtype=pbr.np.uint8)
        tex[::9, :, :3] = 43
        roof = pbr.delight_and_generate_pbr(tex, "tile/tileroof004a")
        tile = pbr.delight_and_generate_pbr(tex, "tile/tilewall001a")
        for a, b in ((roof[0], tile[0]), (roof[1][..., 0], tile[1][..., 0]), (roof[2], tile[2])):
            pbr.np.testing.assert_array_equal(a, b)
        self.assertLess(pbr.np.median(tile[1][..., 1]), 0.35 * 255)
        self.assertGreater(roof[1][0, 0, 1], roof[1][4, 0, 1])
        with tempfile.TemporaryDirectory() as folder:
            target = Path(folder) / "test_mrao.vtf"
            pbr.write_vtf(target, roof[1], is_srgb=False)
            for mip in (64, 32, 8, 1):
                packed = pbr.decode_vtf_bytes(target.read_bytes(), mip)[0]
                self.assertGreater(packed[..., 1].min(), 0.61 * 255)
                self.assertEqual(packed[..., 2].max(), 0)

    def test_walked_tiles_keep_grout_and_diffuse_detail(self):
        for name in ("tile/tilefloor010d", "TILE\\TILEFLOOR013A", "tile/tilefloor001"):
            self.assertEqual(pbr.classify_category(name), ("floor_tile", False))
        for name in ("models/tiles/tilefloor001a", "tile/tilewall013a", "tile/tileroof003b",
                     "tile/tilefloor010d_glass", "tile/tilefloor013a_normal", "tilefloor010a/door"):
            self.assertNotEqual(pbr.classify_category(name)[0], "floor_tile")
        source = pbr.np.full((64, 64, 4), [167, 131, 94, 255], dtype=pbr.np.uint8)
        source[::12, :, :3] = 46
        floor = pbr.delight_and_generate_pbr(source, "tile/tilefloor013a")
        wall = pbr.delight_and_generate_pbr(source, "tile/tilewall013a")
        for i in (0, 2):
            pbr.np.testing.assert_array_equal(floor[i], wall[i])
        for channel in (0, 2, 3):
            pbr.np.testing.assert_array_equal(floor[1][..., channel], wall[1][..., channel])
        self.assertGreater(floor[1][0, 0, 1], floor[1][5, 0, 1])
        self.assertLess(pbr.np.median(floor[1][..., 1]), 0.63 * 255)
        with tempfile.TemporaryDirectory() as folder:
            target = Path(folder) / "tile_mrao.vtf"
            pbr.write_vtf(target, floor[1], is_srgb=False)
            for mip in (64, 32, 8, 1):
                packed = pbr.decode_vtf_bytes(target.read_bytes(), mip)[0]
                self.assertGreater(packed[..., 1].min(), 0.42 * 255)
                self.assertEqual(packed[..., 2].max(), 0)

    def test_preserve_partial_set(self):
        with tempfile.TemporaryDirectory() as folder:
            dest = Path(folder)
            tex = pbr.np.full((32, 32, 4), 128, dtype=pbr.np.uint8)
            tex[:, :, 3] = 255
            src = dest / "ground.vtf"
            pbr.write_vtf(src, tex)
            existing = dest / "ground_delit.vtf"
            existing.write_bytes(b"custom")
            opts = argparse.Namespace(force=False, normal=True, max_size=32, delit=None, preview=None)
            self.assertEqual(pbr._convert_one(src.read_bytes(), "ground", folder, opts)[0], "ok")
            self.assertEqual(existing.read_bytes(), b"custom")
            for suffix in ("mrao", "normal"):
                raw = (dest / f"ground_{suffix}.vtf").read_bytes()
                self.assertEqual(pbr.decode_vtf_bytes(raw)[2], (32, 32))
            self.assertTrue(pbr._outputs_exist("ground", folder, True))
            self.assertEqual(pbr._convert_one(b"", "ground", folder, opts)[0], "exists")
            self.assertEqual(list(dest.glob("*.tmp")), [])


if __name__ == "__main__":
    unittest.main()
