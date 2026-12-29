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

    def test_market_waits_for_real_shutter(self):
        from architecture import District
        from market_gate import throat
        m = District()
        throat(m, -48)
        eye, = (e for e in m.entities if '"targetname" "sq_market_eye"' in e)
        self.assertIn('"checkpoint" "1"', eye)
        self.assertIn('"OnPhotographPlayer" "tr_shutter,Trigger,,0,-1"', eye)
        self.assertIn('"OnDamaged" "tr_ruin,Trigger,,0,1"', eye)
        self.assertNotIn('OnFoundPlayer', eye)
        for tag in ("tr_shutter", "tr_ruin"):
            relay, = (e for e in m.entities if f'"targetname" "{tag}"' in e)
            self.assertIn('"classname" "rpm_signal"', relay)

    def test_brake_target_clears_footplate_and_follows_spindle(self):
        from architecture import District
        from depot import motor_car
        m = District()
        motor_car(m)

        def unique(name):
            obj, = (e for e in m.entities if f'"targetname" "{name}"' in e)
            return obj

        handle = unique("tr_handwheel")
        spindle = unique("tr_spindle")
        self.assertIn('"parentname" "tr_spindle"', handle)
        self.assertIn('"solid" "0"', handle)
        self.assertIn('"func_door_rotating"', spindle)
        self.assertIn('"distance" "23"', spindle)
        self.assertIn('"origin" "-1228 -1222 32"', handle)
        self.assertIn('"origin" "-1228 -1222 32"', spindle)
        self.assertIn('"classname" "func_button"', unique("tr_rim"))
        self.assertIn('"buttons/lever7.wav"', unique("tr_pawl"))
        # The player can stop against the stool (208 minus the movement
        # hull and Source collision clearance) and still reach the wheel.
        seat_edge = np.array([-1304, -1239, -2 + 64])
        target = np.array([-1238, -1222, 39])
        self.assertLess(np.linalg.norm(target-seat_edge), 80)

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
