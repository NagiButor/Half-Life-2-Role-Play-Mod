"""Numerical checks for the single-byte baked-light chroma in the G-buffer."""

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


if __name__ == "__main__":
    unittest.main()
