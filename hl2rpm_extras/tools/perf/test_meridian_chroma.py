"""Numerical checks for both material formats and baked-light chroma."""

from pathlib import Path
import math
import re
import unittest


SHADERS = Path(__file__).resolve().parents[3] / "materialsystem" / "stdshaders"


def pair(name):
    source = (SHADERS / "common_pbr_fxc.h").read_text(encoding="utf-8", errors="replace")
    match = re.search(rf"\b{name}\s*=\s*float2\(\s*([\d.]+)f,\s*([\d.]+)f\s*\)", source)
    if not match:
        raise ValueError(f"Missing float2 {name}")
    return tuple(map(float, match.groups()))


STEP = pair("BAKED_CHROMA_STEP")
CURVE = pair("BAKED_CHROMA_CURVE")
LUMA = (0.2126, 0.7152, 0.0722)


def encode(r, b):
    codes = []
    for x, step, k in zip((r - 1, b - 1), STEP, CURVE):
        codes.append(min(15, max(0, math.floor(x / (step + k * abs(x)) + 7.5))))
    return codes[0] + 16 * codes[1]


def decode(byte):
    rb = []
    for x, step, k in zip(((byte & 15) - 7, (byte >> 4) - 7), STEP, CURVE):
        rb.append(1 + x * step / (1 - abs(x) * k))
    r, b = rb
    return r, (1 - LUMA[0] * r - LUMA[2] * b) / LUMA[1], b


class BakedChroma(unittest.TestCase):
    def test_neutral_luxels(self):
        self.assertEqual(encode(1, 1), 0x77)
        for value in decode(0x77):
            self.assertAlmostEqual(value, 1)

    def test_all_codes(self):
        for byte in range(256):
            r, g, b = decode(byte)
            self.assertGreaterEqual(min(r, g, b), 0)
            self.assertEqual(encode(r, b), byte)
            self.assertAlmostEqual(sum(x * y for x, y in zip((r, g, b), LUMA)), 1)

    def test_bright_and_dim_lamp_colours(self):
        for target in ((1.7, 0.1), (0.3, 2.1), (0.65, 1.4), (1.22, 0.7)):
            r, g, b = decode(encode(*target))
            self.assertLess(max(abs(r - target[0]), abs(b - target[1])), 0.15)

    def test_monotone_to_saturation(self):
        seq = [encode(i / 500, i / 500) for i in range(5001)]
        self.assertEqual((seq[0], seq[-1]), (0, 255))
        self.assertEqual(seq, sorted(seq))


def fine_chroma(x):
    return 1 + min(126, math.floor(63 * math.sqrt(max(0, x)) + .5))


def tagged(byte, code):
    return byte * 257 + (code if byte < 128 else -code)


def remainder(word):
    return abs(word - (word + 128) // 257 * 257)


class MaterialDetail(unittest.TestCase):
    def test_no_material_byte_changed(self):
        for byte in range(256):
            for code in range(128):
                x = tagged(byte, code)
                self.assertTrue(0 <= x <= 65535)
                self.assertEqual(round(x / 257), byte)
                self.assertEqual(remainder(x), code)

    def test_static_side_data_is_not_motion(self):
        for blue in range(256):
            b = tagged(blue, 48)
            self.assertEqual(math.floor((b / 257) / 4 + .125), blue // 4)
            self.assertEqual(remainder(b), 48)
            for alpha in range(256):
                a = tagged(alpha, 0)
                self.assertNotIn(remainder(a), (8, 16))

    def test_object_vector_does_not_replace_tint(self):
        # Blue can equal the static signature. Alpha disambiguates it.
        for byte in range(256):
            for kind in (8, 16):
                self.assertFalse(remainder(tagged(byte, 48)) == 48 and
                                 remainder(tagged(byte, kind)) == 0)
            self.assertNotEqual(remainder(tagged(byte, 0)), 48)

    def test_warm_irradiance_gradient(self):
        # Ratios across a lit plaster wall in d3_c17_12b.
        samples = [.1 + i * .0005 for i in range(271)]
        fine = [((fine_chroma(b) - 1) / 63) ** 2 for b in samples]
        fallback = [decode(encode(1.73, b))[2] for b in samples]
        self.assertEqual(fine, sorted(fine))
        self.assertEqual(fine_chroma(1), 64)
        self.assertGreaterEqual(len(set(fine)), 10)
        self.assertLess(max(abs(x - y) for x, y in zip(fine, samples)), .008)
        self.assertGreater(max(abs(x - y) for x, y in zip(fallback, samples)), .1)


if __name__ == "__main__":
    unittest.main()
