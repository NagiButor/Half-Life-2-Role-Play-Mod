"""Keep car 412 enterable from both platforms, with the correct wheel and wire spacing."""
import unittest

import numpy as np

import tram412
from tram_finish import BORDER, RECT, SIZE


class MotorCar(unittest.TestCase):
    def test_outward_faces(self):
        p, n, uv, tri = tram412.mesh()
        self.assertLess(len(tri), 11500)
        self.assertTrue(np.isfinite(p).all())
        self.assertTrue(np.allclose(np.linalg.norm(n, axis=1), 1))
        a, b, c = p[tri].transpose(1, 0, 2)
        self.assertTrue((np.sum(np.cross(b-a, c-a)*n[tri].mean(axis=1), 1) > 1.e-6).all())
        self.assertTrue(all(np.any(np.all(np.isclose(p, (x, y, 0)), 1))
                            for x in (-96, 96) for y in (-34, 34)))
        self.assertEqual(p[:, 2].max(), tram412.PICKUP_Z)
        mask = np.zeros(len(uv), bool)
        for u, v, x, y in RECT.values():
            inside = (uv*SIZE >= (u+BORDER, v+BORDER)) & (uv*SIZE <= (x-BORDER, y-BORDER))
            mask |= inside.all(axis=1)
        self.assertTrue(mask.all())

    def test_closed_convexes(self):
        p, n, uv, tri = tram412.hull()
        verts = np.column_stack((p, n, uv))
        # The compiler uses the entire vertex for the connectivity test.
        self.assertEqual(len(np.unique(verts, axis=0)), len(list(tram412.parts())) * 8)
        self.assertLessEqual(len(list(tram412.parts())), 40)
        tram412.check_compound(f"Model has {len(list(tram412.parts()))} convex sub-parts")
        with self.assertRaises(RuntimeError):
            tram412.check_compound("Model has 1 convex sub-parts")

    def test_board_and_cross(self):
        # Walk a 32 by 72 standing hull across the car. Allow an 18 inch
        # Source step with two inches of headroom for the static-prop trace.
        parts = list(tram412.parts())
        landing = sum(tram412.DOOR)//2
        route = [(landing, y) for y in range(-103, 0)]
        route += [(x, 0) for x in range(landing, -landing-1, -1)]
        route += [(-landing, y) for y in range(1, 104)]
        for sequence in (route, route[::-1]):
            z = -2
            for x, y in sequence:
                deck = [(lo[2], hi[2]) for lo, hi in parts
                        if x-16 < hi[0] and x+16 > lo[0] and y-16 < hi[1] and y+16 > lo[1]]
                floor = max([-2]+[high for low, high in deck if high <= z+16])
                self.assertLessEqual(abs(floor-z), 16, (x, y))
                self.assertFalse(any(hi > floor and lo < floor+72 for lo, hi in deck), (x, y, floor))
                if y == 0:
                    self.assertEqual(floor, 44)
                z = floor
            self.assertEqual(z, -2)
