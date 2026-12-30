"""Regression checks for the one-pixel log exposure history.

Inputs include dark timber inside the newsstand, the open shutter and the
square outside. These probes check the response curve independently of
GPU timing. Repeat the door walk when changing the shader.
"""
import math
from pathlib import Path
import re
import struct
import unittest


ROOT = Path(__file__).resolve().parents[3]
LUM = (ROOT / "materialsystem/stdshaders/hl2rpm_lum_ps30.fxc").read_text(
    encoding="utf-8", errors="replace")
POST = (ROOT / "game/client/deferred/deferred_postfx.cpp").read_text(
    encoding="utf-8", errors="replace")


def constants(pattern):
    return tuple(map(float, re.search(pattern, LUM).groups()))


AREA = constants(r"dot\( meter\.yzw, float3\( ([\d.]+), ([\d.]+), ([\d.]+) \)")
WIDE = constants(r"smoothstep\( ([\d.]+), ([\d.]+), area \)")
RISE = constants(r"smoothstep\( ([\d.]+), ([\d.]+), min\( prior, cur \) - prevR \)")
HEADROOM, = constants(r"required = key - ([\d.]+) / g_vecMeter\.z")
LIMIT, = constants(r"clamp\( required - target, 0\.0, ([\d.]+) \)")


def ease(pair, x):
    a, b = pair
    t = max(0, min(1, (x - a) / (b - a)))
    return t*t*(3 - 2*t)


def guard(value, coverage, native=0, power=.65):
    if power <= .01 or native >= 1:
        return value
    area = sum(x*y for x, y in zip(coverage, AREA))
    change = math.log(.18) - HEADROOM / power - value
    return value + max(0, min(LIMIT, change))*ease(WIDE, area)*(1 - native)


def adapt(previous, prior, current, dt):
    if current <= previous:
        keep = math.exp(-dt / 2.5)
    else:
        base = math.exp(-dt / .7)
        boost = ease(RISE, min(prior, current) - previous)
        keep = base + boost * (base**4 - base)
    return current + (previous - current)*keep


class Exposure(unittest.TestCase):
    def test_preserve_small_lights_native_profiles_and_manual_exposure(self):
        self.assertAlmostEqual(sum(AREA), 1)
        wood = math.log(.0081)
        self.assertEqual(guard(wood, (.03, .015, .01)), wood)
        self.assertEqual(guard(wood, (.4, .3, .2), native=1), wood)
        self.assertEqual(guard(wood, (.4, .3, .2), power=0), wood)
        road = math.log(.282)
        self.assertEqual(guard(road, (.8, .6, .5)), road)

    def test_opening_the_door_reduces_highlight_gain_progressively(self):
        base = math.log(.044)
        response = [guard(base, (w, .8*w, .45*w)) for w in
                    [i/1000 for i in range(501)]]
        self.assertTrue(all(0 <= b - a < .012 for a, b in zip(response, response[1:])))
        self.assertLess((.18/math.exp(response[-1]))**.65, 1.5)
        self.assertLessEqual(response[-1] - base, 1.1)

    def test_one_flash_and_slow_changes_keep_the_original_response(self):
        dt = 1/60
        start = math.log(.04)
        for prior, end in [(start, 1.), (start+.1, start+.1)]:
            self.assertAlmostEqual(adapt(start, prior, end, dt),
                                   end + (start - end)*math.exp(-dt/.7))
        self.assertAlmostEqual(adapt(start, start, start-1, dt),
                               start - 1 + math.exp(-dt/2.5))

    def test_sustained_rise_at_different_frame_rates(self):
        start, street = math.log(.044), math.log(.282)
        settled = []
        for fps in [30, 60, 90, 120, 144]:
            v = start
            for frame in range(fps):
                n = adapt(v, street if frame else start, street, 1/fps)
                self.assertTrue(v <= n <= street)
                v = n
            settled.append(v)
            self.assertLess(street - v, .22)
        self.assertLess(max(settled) - min(settled), .04)

    def test_the_two_history_pixels_converge_in_dim_light(self):
        formats = re.findall(
            r"kLumRTNames\[\d\], 1, 1,\s+RT_SIZE_NO_CHANGE, IMAGE_FORMAT_RGBA(\d+)F", POST)
        self.assertEqual(len(formats), 2)
        for fps in [30, 60, 90, 144]:
            v, goal = math.log(.282), math.log(.1085)
            for frame in range(15*fps):
                code = {"16161616": "e", "32323232": "f"}[formats[frame % 2]]
                next_v = adapt(v, goal, goal, 1/fps)
                v, = struct.unpack(code, struct.pack(code, next_v))
            self.assertLess(abs(v - goal), .003)


if __name__ == "__main__":
    unittest.main()
