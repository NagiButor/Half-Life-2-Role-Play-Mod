"""Regression controls for the two irradiance ranges and the lift tour."""
import math
import unittest

from PIL import Image

from check_meridian import measure_plaster, verify_plaster


def pack(light, unlit):
    # Emulate an 8-bit RT write, including the two fractional luxel bits.
    base, span = (0, 95) if unlit else (96, 159)
    high = base + min(1, math.sqrt(light) / 2.5) * span + .125
    alpha = math.floor(high)
    blue = 4 * unlit + math.floor((high - alpha) * 4)
    return alpha, blue


class Mixed(unittest.TestCase):
    def test_ranges_and_residual(self):
        for mask in (0, 1, 2, 15, 32, 62, 63):
            prev = -1
            for j in range(2049):
                value = (2.5 * j / 2048) ** 2
                a, b = pack(value, mask)
                self.assertTrue(0 <= b <= 255 and 0 <= a <= 255)
                self.assertEqual(a < 95.5, mask != 0)
                self.assertEqual(b // 4, mask)
                q = a + (b % 4) * .25
                sample = 2.5 * (q / 95 if a < 95.5 else (q - 96) / 159)
                self.assertGreaterEqual(sample, prev)
                self.assertLessEqual(abs(math.sqrt(value) - sample), .125 * 2.5 / 95 + 1e-8)
                prev = sample

    def test_observable_terms(self):
        # Decoded luminance and mask are independent. A uniform green
        # diagnostic alone must not pass on a featureless brown wall.
        def flat(rgb):
            return Image.new("RGB", (1920, 1080), rgb)

        wall = flat((60, 60, 60))
        for y in range(1080):
            n = round(60 + 14 * math.sin(y / 3))
            wall.paste((n, n, n), (0, y, 1920, y+1))
        mapped = flat((54, 170, 92))
        mask = flat((89, 1, 0))
        mask.paste((89, 1, 22), (1820, 30, 1830, 130))
        scene = dict(pilaster=wall, pilasterRight=wall, pilasterReturn=wall,
                     plasterLightmap=mapped, plasterBack=mapped, plasterMask=mask,
                     plasterEnergy=flat((46, 46, 46)))
        verify_plaster(measure_plaster(scene))
        for key, bad in (("plasterBack", (195, 0, 0)), ("plasterEnergy", (202, 0, 202)),
                         ("plasterMask", (89, 1, 0)), ("pilasterRight", (60, 60, 60))):
            with self.subTest(key=key), self.assertRaises(ValueError):
                verify_plaster(measure_plaster({**scene, key: flat(bad)}))
        # Only after the return pan, drop scattered patches of the lightmap.
        damaged = wall.copy()
        for x in range(288, 350, 7):
            damaged.paste((8, 8, 8), (x, 200, x+3, 441))
        with self.assertRaises(ValueError):
            verify_plaster(measure_plaster({**scene, "pilasterReturn": damaged}))


if __name__ == "__main__":
    unittest.main()
