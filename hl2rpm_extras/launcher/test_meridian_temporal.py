"""Numerical checks on temporal reconstruction and the DX9 material target."""

from math import floor, sqrt
from pathlib import Path
import re
import unittest


ROOT = Path(__file__).resolve().parents[2]
SHADERS = ROOT / "materialsystem/stdshaders"


def read(path):
    return path.read_text(encoding="utf-8", errors="replace")


class MaterialMotion(unittest.TestCase):
    def test_all_material_bytes_survive_rigid_and_joint_motion(self):
        # XYZ use seven bits in the rounding interval of each UNORM8
        # material component. W tags rigid motion (8) and joint motion (16).
        producer = read(SHADERS / "gbuffer_defshading_ps30.fxc")
        consumer = read(SHADERS / "hl2rpm_taa_ps30.fxc")
        self.assertIn("material * 257.0f + side * float4( q, 8.0f * g_vecSampling.w )", producer)
        self.assertIn("jointMotion = abs( code.w - 16.0f ) < 0.75f", consumer)
        self.assertIn("jointMotion || abs( code.w - 8.0f ) < 0.75f", consumer)
        for byte in range(256):
            side = 1 if byte < 128 else -1
            for code in range(128):
                raw = (byte * 257 + side * code) / 65535.0
                self.assertTrue(0 <= raw <= 1)
                rounded = floor(raw * 255 + 0.5)
                self.assertEqual(rounded, byte)
                self.assertEqual(abs(raw * 65535 - rounded * 257), code)
                if code in (8, 16):
                    self.assertLess(abs(255 * raw - byte), 0.125)

    def test_both_directions_and_zero(self):
        # A camera cut cannot require an unbounded motion vector.
        # Preserve the sign and clamp outside the encoding range.
        sources = [read(SHADERS / name) for name in
                   ("gbuffer_defshading_ps30.fxc", "hl2rpm_taa_ps30.fxc")]
        for source in sources:
            self.assertIn("224.0f", source)
        for z in (2.5, 24, 512, 8192):
            for offset in (-z, -13, -0.25, 0, 0.25, 13, z):
                factor = sqrt(abs(offset) / z) * 224
                q = min(63, floor(factor + 0.5)) * (-1 if offset < 0 else 1)
                decoded = q * abs(q) * z / (224 * 224)
                self.assertGreaterEqual(decoded * offset, 0)
                error = abs(decoded - offset)
                if factor <= 63:
                    self.assertLessEqual(error, (abs(q) + 0.25) * z / 224**2 + 1e-8)
                else:
                    self.assertAlmostEqual(abs(decoded), (63 / 224) ** 2 * z)

    def test_compact_history_carries_detail_without_feedback(self):
        producer = read(ROOT / "game/client/deferred/deferred_postfx.cpp")
        shader = read(SHADERS / "hl2rpm_taa_ps30.fxc")
        self.assertRegex(producer, r"taa\.matPrevW2S\[2\]\[1\]\s*=\s*reconstruct[\s\S]{1,150}r_hl2rpm_sharpen")
        self.assertIn("g_matPrevW2S[2].y", shader)
        self.assertIn("current.x +=", shader)
        self.assertIn("lerp( histYCoCg, current, saturate( alpha ) )", shader)

    def test_phase_weights_neither_starve_nor_overdrive_history(self):
        shader = read(SHADERS / "hl2rpm_taa_ps30.fxc")
        kernels = re.findall(r"float kernel = ([0-9.]+)f \* exp2\( -([0-9.]+)f \* dot", shader)
        self.assertTrue(kernels)
        for gain, decay in kernels:
            # Integrate the Gaussian over all nearest input sample offsets.
            offsets = [(j + 0.5) / 64 - 0.5 for j in range(64)]
            samples = [float(gain) * 2 ** (-float(decay) * (x*x + y*y))
                       for x in offsets for y in offsets]
            self.assertTrue(0.8 < sum(samples) / len(samples) < 1.2)
            self.assertGreater(min(samples), 0)
            self.assertLess(max(samples) * 0.22, 1)


class TreeMotion(unittest.TestCase):
    def test_trees_track_the_weather_clock_and_move_in_world_space(self):
        pbr = read(SHADERS / "hl2rpm_pbr.cpp")
        weather = read(ROOT / "game/client/weather/c_weather_system.cpp")
        self.assertRegex(weather, r"data\.vecRainParams\.Init\([^;]*gpGlobals->curtime")
        self.assertIn("w.bEnabled ? w.vecRainParams.w :", pbr)
        vertex = read(SHADERS / "gbuffer_vs30.fxc")
        self.assertIn("mul( previous - current, (float3x3)cModel[0] )", vertex)
        self.assertIn("swayDelta : worldPos", vertex)

    def test_trees_and_rigid_transforms_do_not_claim_the_same_pixels(self):
        source = read(SHADERS / "defpass_gbuffer.cpp")
        start = source.index("ITexture *target = GetDeferredExt()->GetTexture_Specular()")
        guards = source[start:source.index("PrepareTreeMotion(", start)]
        for flag in ("temporal", "mask[3] == 0", "GetCurrentNumBones() <= 1",
                     "IMAGE_FORMAT_RGBA16161616", "!bMark"):
            self.assertIn(flag, guards)
        ext = read(SHADERS / "IDeferredExt.cpp")
        self.assertIn("m_vecSwayPrevious.w > 0.0f && elapsed > 0 && elapsed < 0.30f", ext)
        commit = ext[ext.index("void CDeferredExtension::CommitTAAData"):]
        self.assertLess(commit.index("m_vecSwayPrevious = m_vecSwayCurrent;"),
                        commit.index("m_vecSwayCurrent.w = 0.0f;"))


if __name__ == "__main__":
    unittest.main()
