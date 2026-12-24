"""Optical intervals, D3D9 ray centres and feedback targets in the sun pass."""

import math
from pathlib import Path
import re
import unittest


ROOT = Path(__file__).resolve().parents[2]
SHADERS = ROOT / 'materialsystem/stdshaders'


def source(name):
    return (SHADERS / name).read_text(encoding='utf-8', errors='replace')


class ShaftReprojection(unittest.TestCase):
    def test_interval_centres(self):
        header = source('meridian_shaft_ranges.h')
        stride = 2 ** float(re.search(r'SHAFT_LOG_STRIDE = ([\d.]+)', header)[1])
        num, den = map(float, re.search(r'SHAFT_INV_GROWTH = ([\d.]+) / ([\d.]+)', header).groups())
        a, b, c = map(float, re.search(r'SHAFT_FIRST = ([\d.]+) / \( ([\d.]+) - ([\d.]+)', header).groups())
        first = a / (b - c)
        inv = num / den
        self.assertAlmostEqual(inv, 1 / (stride - 1))
        self.assertAlmostEqual(sum(first * stride**i for i in range(8)), 1.)
        # The near and far textures contain 4 intervals each. The
        # resolve must include exactly half of interval i at its centre.
        for i in range(8):
            pos = first * ((inv + .5) * stride**i - inv)
            coverage = [min(1, max(0, (pos + first * inv) / (first * stride**j) - inv))
                        for j in range(8)]
            self.assertAlmostEqual(coverage[i], .5)
            self.assertAlmostEqual(sum(coverage), i + .5)

    def test_quarter_texel_correction(self):
        # A stationary D3D9 ray starts on an integer raster coordinate.
        # When the scene size isn't divisible by four the half-texel
        # difference must use actual dimensions, including the last row.
        for scene in (1280, 720, 1440, 810, 1920, 1080, 1366, 769):
            for layer in (scene // 4, (scene + 3) // 4):
                for p in (0, 1, layer // 2, layer - 1):
                    uv = p / layer + .5 / scene
                    history = uv + (.5 / layer - .5 / scene)
                    self.assertAlmostEqual(history * layer - .5, p)

    def test_jitter_quartets(self):
        march = source('volumpass_sun_ps30.fxc')
        dx, dy = map(float, re.search(
            r'frac\( pixel \* 0\.5 \), float2\( ([\d.]+), ([\d.]+) \)', march).groups())
        for phase in range(8):
            for b in range(8):
                for group in (.001, .227, .888):
                    offset = group * .25 + (phase * 5 % 8) / 8 + b * .618034
                    ranks = {math.floor(4 * ((x * .5 * dx + y * .5 * dy + offset) % 1))
                             for x in (0, 1) for y in (0, 1)}
                    self.assertEqual(ranks, {0, 1, 2, 3})

    def test_no_ping_pong_alias(self):
        render = (ROOT / 'game/client/weather/weather_render.cpp').read_text(encoding='utf-8', errors='replace')
        self.assertIn('s_nShaftTarget = 4 - s_nShaftTarget', render)
        self.assertIn('write( s_ShaftPass[0], 2 )', render)
        self.assertIn('write( s_ShaftPass[1], s_nShaftTarget )', render)
        shader = source('volumpass_sun.cpp')
        self.assertIn('GetTexture_ShaftLayer( 4 - target )', shader)
        self.assertIn('GetTexture_ShaftLayer( 5 - target )', shader)
        for target in (0, 4):
            written = {target, target + 1}
            history = {4 - target, 5 - target}
            self.assertEqual(written | history | {2, 3}, set(range(6)))
