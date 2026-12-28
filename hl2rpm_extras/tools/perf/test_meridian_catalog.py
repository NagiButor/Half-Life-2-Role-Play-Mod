import tempfile
import unittest
from pathlib import Path

from meridian import read_materials, read_separate


class CatalogTest(unittest.TestCase):
    def test_separate_materials_are_not_merged_with_opaque(self):
        with tempfile.TemporaryDirectory() as tmp:
            p = Path(tmp) / "separate.tsv"
            header = "material\tshader\tgroup\tbase\tenvmap\ttranslucent\tadditive\tselfillum\talpha_test\tdecal\tmodel\tproxy\n"
            rows = ("glass/window\tDeferred_Glass\tWorld\tglass/a\tenv_cubemap\t1\t0\t0\t0\t0\t0\t0\n"
                    "glass/b\tDEFERRED_GLASS\tModel\tglass/a\t\t1\t0\t0\t0\t0\t1\t1\n"
                    "fx/light\tUnlitGeneric\tWorld\tfx/lamp\t\t1\t1\t1\t0\t0\t0\t0\n")
            p.write_text(header + rows, encoding="utf-8")
            out = read_separate(p)
            self.assertEqual(out["shaders"], {"deferred_glass": 2, "unlitgeneric": 1})
            self.assertEqual([out[k] for k in ("materials", "additive", "translucent", "model")], [3, 1, 3, 1])
            for case in (rows, header + rows[:-3], header + rows.replace("1\t1", "2\t1"),
                         header + rows.replace("\tDeferred_Glass", "\t")):
                p.write_text(case, encoding="utf-8")
                with self.assertRaises(ValueError):
                    read_separate(p)

    def test_packed_second_layer_has_normal_and_height(self):
        with tempfile.TemporaryDirectory() as tmp:
            p = Path(tmp) / "materials.tsv"
            header = "material\tworkflow\tmrao\tnormal\theight\thd\tbase2\tmrao2\tnormal2\theight2\thd2\tlegacy_metal\n"
            obj = "blend\tmrao\t\t\t\t\tb\tb_mrao\tb_n\tb_h\tb_hd\t0\n"
            log = "[pbr-summary] enabled=1 surfaces=1 MRAO=1"
            p.write_text(header + obj, encoding="utf-8")
            out = read_materials(p, log)
            self.assertEqual([out[k] for k in ("mrao", "normal", "height", "hd", "legacy_metal")], [1, 1, 1, 1, 0])
            p.write_text(header + obj[:-2] + "2\n", encoding="utf-8")
            with self.assertRaises(ValueError):
                read_materials(p, log)


    def test_only_models_with_an_active_map_have_a_finish(self):
        with tempfile.TemporaryDirectory() as tmp:
            p = Path(tmp) / "materials.tsv"
            header = "material\tworkflow\tmrao\tnormal\theight\thd\tshader\tcoating\n"
            model = "slide\tmrao\tnew_mrao\t\t\t\tDEFERRED_MODEL\t0.44\n"
            empty = "wall\tscalar\t\t\t\t\tDEFERRED_BRUSH\t0\n"
            log = "[pbr-summary] enabled=1 surfaces=2 MRAO=1"
            p.write_text(header + model + empty, encoding="utf-8")
            self.assertEqual(read_materials(p, log)["coated"], 1)
            for bad in (model.replace("0.44", "nan"), model.replace("0.44", "1.1"),
                        model.replace("MODEL", "BRUSH"), model.replace("mrao\tnew_mrao", "scalar\t")):
                p.write_text(header + bad + empty, encoding="utf-8")
                with self.assertRaises(ValueError):
                    read_materials(p, log)
