from pathlib import Path
import tempfile
import stat
import unittest
from unittest.mock import patch

import build_meridian as build


class RuntimePackageTests(unittest.TestCase):
    def test_protobuf_bootstrap_is_local_and_only_if_missing(self):
        with tempfile.TemporaryDirectory() as d:
            root = Path(d)
            sdk = root / "sdk/src"
            src = sdk / build.PROTOBUF_LIB
            src.parent.mkdir(parents=True)
            dst = root / "src" / build.PROTOBUF_LIB
            with patch.object(build, "SOURCE", root / "src"):
                with self.assertRaisesRegex(FileNotFoundError, "--sdk-src"):
                    build.ensure_protobuf(None)
                src.write_bytes(b"!<arch>\nreference")
                with self.assertRaisesRegex(ValueError, "Unexpected SDK"):
                    build.ensure_protobuf(sdk)
                self.assertFalse(dst.exists())
                with patch.object(build, "PROTOBUF_SHA256", build.digest(src)):
                    build.ensure_protobuf(sdk)
                    self.assertEqual(dst.read_bytes(), src.read_bytes())
                dst.write_bytes(b"!<arch>\ncustom")
                build.ensure_protobuf(sdk)
                self.assertEqual(dst.read_bytes(), b"!<arch>\ncustom")
                dst.write_bytes(b"")
                with self.assertRaisesRegex(ValueError, "Invalid existing"):
                    build.ensure_protobuf(sdk)
                self.assertEqual(dst.read_bytes(), b"")

    def test_build_limits_compiler_workers_and_disables_steam_copy(self):
        with patch.object(build, "run_logged") as run:
            build.build(Path("logs"), Path("msbuild"), 2)
            self.assertEqual(run.call_count, 3)
            for call in run.call_args_list:
                args = call.args[0]
                self.assertIn("/p:CL_MPCount=2", args)
                self.assertIn("/p:PostBuildEventUseInBuild=false", args)

    def test_profiles_and_target_names(self):
        cases = {"SDK_water_ps2x": ("20b", "SDK_water_ps20b"),
                 "SDK_Water_vs20": ("20b", "SDK_Water_vs20"),
                 "procsky_atmo_ps20b": ("30", "procsky_atmo_ps30"),
                 "procsky_atmo_vs20": ("30", "procsky_atmo_vs30"),
                 "gbuffer_vs30": ("30", "gbuffer_vs30")}
        for name, result in cases.items():
            self.assertEqual(build.target(name), result)
        names = [build.target(name)[1].lower() for name in build.PROGRAMS]
        self.assertEqual(len(names), len(set(names)))
        self.assertTrue({"meridian_cable_vs30", "meridian_cable_ps30", "hl2rpm_sprite_ps30",
                         "meridian_field_ps30", "procsky_atmo_ps30", "meridian_smokecard_vs30",
                         "meridian_smokecard_ps30", "meridian_particle_air_ps30",
                         "meridian_dual_vs30", "meridian_dual_ps30"}.issubset(names))
        self.assertTrue({"hl2rpm_lum_ps30", "hl2rpm_bloom_ps30",
                         "hl2rpm_postfx_ps30"}.issubset(names))

    def test_bad_gi_name(self):
        with self.assertRaises(ValueError):
            build.prepare_assets(Path(), None, False, ["../map"])

    def test_failed_compile_restores_previous_binaries_and_headers(self):
        with tempfile.TemporaryDirectory() as d:
            root = Path(d)
            programs = ["gbuffer_vs30", "SDK_water_ps2x"]
            old = {}
            for name in programs:
                _, stem = build.target(name)
                (root / (name + ".fxc")).write_text("test")
                for p in [root / "include" / (stem + ".inc"), root / "shaders/fxc" / (stem + ".vcs")]:
                    p.parent.mkdir(parents=True, exist_ok=True)
                    old[p] = p.name.encode("ascii") * 4
                    p.write_bytes(old[p])
            def broken(args, cwd, log):
                self.assertIn("-force", args)
                for p in old:
                    p.write_bytes(b"")
                    if p.suffix == ".inc":
                        p.chmod(stat.S_IREAD)
                raise RuntimeError("FXC failed")
            with patch.object(build, "SHADERS", root), patch.object(build, "run_logged", broken):
                with self.assertRaisesRegex(RuntimeError, "FXC failed"):
                    build.compile_shaders(programs, 1, root)
                for p in old:
                    self.assertEqual(p.read_bytes(), old[p])


if __name__ == "__main__":
    unittest.main()
