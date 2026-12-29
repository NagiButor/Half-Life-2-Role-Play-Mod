"""Linear light in, before saturation and the display transfer function."""

import math
from pathlib import Path
import re
import unittest


SHADER = Path(__file__).resolve().parents[3] / "materialsystem/stdshaders/hl2rpm_postfx_ps30.fxc"


def coefficients(shader):
    """Use the actual shoulder endpoints, join, curvature and toe from mode 4."""
    text = shader.read_text(encoding="utf-8", errors="replace")
    blocks = re.findall(r"^#if TONEMAP_MODE == 4\b(.*?)(?=^#)", text, re.M | re.S)
    mode, = (block for block in blocks if "float2 p = lerp" in block)
    match = re.search(
        r"float2 p = lerp\( float2\( ([\d.]+), ([\d.]+) \), float2\( ([\d.]+), ([\d.]+) \), w \);"
        r".*?tail = max\( m - ([\d.]+), 0.0 \);"
        r".*?curve = p\.x \* \( m \* m - ([\d.]+) \* \( tail \* tail \) \);"
        r".*?lin = saturate\( \( curve \+ ([\d.]+) \* m \) / \( curve \+ p\.y \* m \+ 1.0 \) \);",
        " ".join(mode.split()))
    if match is None:
        raise ValueError("Check the linear-light reference against mode 4")
    return tuple(map(float, match.groups()))


def reference(x, weight, settings, legacy=False):
    a0, c0, a1, c1, join, k, toe = settings
    a = a0 + (a1 - a0) * weight
    c = c0 + (c1 - c0) * weight
    m = max(x, 0.0)
    if legacy:
        return m * (a*m + toe) / (m * (a*m + c) + 1)
    tail = max(m - join, 0.0)
    q = a * (m*m - k * tail*tail)
    return (q + toe*m) / (q + c*m + 1)


class MeridianShoulder(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.settings = coefficients(SHADER)

    def test_dark_values_and_join(self):
        join = self.settings[4]
        for i in range(21):
            def f(x, old=False):
                return reference(x, i/20, self.settings, old)

            self.assertEqual(f(-1), 0)
            for shade in (0, .001, .018, .18, .25, .32, join):
                self.assertAlmostEqual(f(shade), f(shade, True), places=12)
            h = 1e-6
            self.assertAlmostEqual((f(join) - f(join-h))/h,
                                   (f(join+h) - f(join))/h, delta=1e-5)

    def test_increasing_on_hdr_range(self):
        for i in range(21):
            prev = 0
            for n in range(-96, 129):
                value = reference(2**(n/8), i/20, self.settings)
                self.assertTrue(math.isfinite(value) and prev < value < 1)
                prev = value

    def test_highlights_separate_at_display_precision(self):
        # A neutral surface cancels the luminance-based saturation adjustment.
        for i in range(21):
            def srgb(x, old=False):
                y = reference(x, i/20, self.settings, old)
                return round(255 * (1.055 * y**(1/2.4) - .055))

            self.assertGreaterEqual(srgb(6) - srgb(3), 6)
            self.assertGreater(srgb(6) - srgb(3), srgb(6, True) - srgb(3, True))
            self.assertGreaterEqual(srgb(1), 210)


if __name__ == "__main__":
    unittest.main()
