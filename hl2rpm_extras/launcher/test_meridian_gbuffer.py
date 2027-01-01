"""CPU reference for the D3D9 G-buffer layout and the shader build list."""
from math import floor
from pathlib import Path
import re
import unittest

from build_meridian import PROGRAMS

SHADERS = Path(__file__).resolve().parents[2] / "materialsystem/stdshaders"


def shader(name):
    return (SHADERS / name).read_bytes().decode("utf-8", errors="replace")


class DeferredPacking(unittest.TestCase):
    def test_chroma_preserves_luminance_and_neutral(self):
        # Use the same companding curves as the renderer, including
        # the warm/cold extrema. Check the inverse, not just luma.
        source = shader("common_pbr_fxc.h")
        def coefficients(name):
            found = re.search(r"BAKED_CHROMA_" + name + r"\s*=\s*float2\(([^)]+)", source)
            return [float(x.rstrip("f ")) for x in found.group(1).split(",")]
        step, curve = coefficients("STEP"), coefficients("CURVE")
        for byte in range(256):
            blue, red = divmod(byte, 16)
            r, b = [1 + k * s / (1 - c * abs(k))
                    for k, s, c in zip((red - 7, blue - 7), step, curve)]
            for x, s, c, nibble in zip((r - 1, b - 1), step, curve, (red, blue)):
                self.assertEqual(floor(x / (s + c * abs(x)) + 7.5), nibble)
            g = (1 - (.2126 * r + .0722 * b)) / .7152
            self.assertAlmostEqual(.2126 * r + .7152 * g + .0722 * b, 1)
            self.assertGreater(min(r, g, b), 0)
            self.assertLessEqual(max(r, g, b), 2.22)
            if byte == 119:
                self.assertAlmostEqual(g, 1)
                self.assertEqual((r, b), (1., 1.))

    def test_material_occlusion_and_luxel_residue(self):
        for byte in range(256):
            channel = byte / 255
            cavity = floor(channel * 255 / 4 + .125)
            ao = 1 - cavity / 63
            residue = .25 * channel - cavity / 255
            self.assertAlmostEqual(residue * 255, (byte % 4) / 4)
            self.assertAlmostEqual(ao, 1 - (byte // 4) / 63)

    def test_chroma_tag_does_not_mark_sky_or_suppress_puddles(self):
        for byte in range(256):
            meta = byte / 255
            self.assertEqual(meta >= .5, bool(byte & 128))
            for bit in (32, 64):
                x = (meta * 255 + .5) / (2 * bit)
                self.assertEqual(x - floor(x) >= .5, bool(byte & bit))

    def test_moving_receiver_flags_and_local_body(self):
        # No extra MRT on D3D9. Alpha survives decals and neither
        # chroma nor the 3D sky can change receiver classification.
        source = shader("common_pbr_fxc.h")
        self.assertIn("IsGBufferRestricted( encodedMeta ) || IsGBufferVertexLit( encodedMeta )", source)
        self.assertRegex(source, r"GBUF_FLAG_VERTEX_LIT\s+16\.0f")
        self.assertRegex(source, r"GBUF_FLAG_NO_PUDDLE\s+64\.0f")
        for byte in range(256):
            meta = byte / 255
            fields = [(meta * 255 + .5) / n for n in (8, 16, 32, 64, 128)]
            model, wrap, vertex, sky, restricted = [x - floor(x) for x in fields]
            self.assertEqual(floor(model * 8), byte & 7)
            self.assertEqual(wrap >= .5, bool(byte & 8))
            self.assertEqual(sky >= .5, bool(byte & 32))
            self.assertEqual(vertex >= .5, bool(byte & 16))
            self.assertEqual(vertex >= .5 and restricted >= .5, (byte & 80) == 80)
            self.assertEqual(vertex >= .5 or restricted >= .5, bool(byte & 80))

    def test_rebuild_every_gbuffer_reader(self):
        readers = set()
        for path in SHADERS.glob("*.fxc"):
            if re.search(r'\b(?:UnpackGBufferMeta|IsGBufferSkybox3D|IsGBufferNoPuddle|'
                         r'GBufferAO|StoreBakedLighting|StoreBakedSurface|ReadBakedTint|'
                         r'PackBakedColor|SampleSkyIBL_Spec)\s*\(', shader(path.name)):
                readers.add(path.stem)
        self.assertIn("lightingpass_global_ps30", readers)
        self.assertIn("gbuffer_defshading_ps30", readers)
        self.assertFalse(readers.difference(PROGRAMS), readers.difference(PROGRAMS))

    def test_eyes_share_model_lighting_and_packing(self):
        eyes = shader("deferred_eyes_gbuffer_ps30.fxc")
        vs = shader("deferred_eyes_gbuffer_vs30.fxc")
        self.assertIn("deferred_eyes_gbuffer_vs30", PROGRAMS)
        self.assertIn("#define DEFERRED_MODEL_LIGHTING 1", vs)
        self.assertIn("DeferredModelLighting(", shader("SDK_eyes_vs20.fxc"))
        self.assertIn("DeferredModelLighting(", shader("gbuffer_vs30.fxc"))
        self.assertIn("GBUF_FLAG_VERTEX_LIT - GBUF_FLAG_NO_PUDDLE", eyes)
        self.assertIn("StoreBakedLighting( i.vertAtten", eyes)
        common = shader("common_pbr_fxc.h")
        wrapper = common.split("void StoreBakedLighting(", 1)[1].split("}", 1)[0]
        self.assertIn("StoreBakedSurface( light, worldLightmap, useChroma, flMaterialAO, 0.0f,", wrapper)
        surface = shader("gbuffer_defshading_ps30.fxc")
        self.assertRegex(surface, r"StoreBakedSurface\( light, [^\n]*flMaterialAO, flEmissiveIntensity,")

    def test_material_readers_decode_both_layouts(self):
        tint = shader("common_pbr_fxc.h").split("float3 ReadBakedTint(", 1)[1].split("}", 1)[0]
        self.assertIn("detail.a < 0.5f", tint)
        self.assertIn(": UnpackBakedColor( base )", tint)
        for name in ("lightingpass_global", "lightingpass_point", "lightingpass_spot",
                     "deferred_ssgi", "weather_wet_gbuf", "hl2rpm_mirror"):
            src = shader(name + "_ps30.fxc")
            self.assertIn("GBufferAO(", src, name)
            for line in src.splitlines():
                if re.search(r"\b(?:gbufA|hAlb|albedo)\.a\b", line):
                    self.assertRegex(line, r'GBufferAO\(|UnpackBakedColor\(|ReadBakedTint\(')


if __name__ == "__main__":
    unittest.main()
