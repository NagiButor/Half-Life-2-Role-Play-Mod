"""Fit and orientation of the working clocks on the station route."""
import math
import re
import unittest

from architecture import District
import foundry
import hall_roof
import luggage
import square
import station_clock as dial
import west


class PlatformClocks(unittest.TestCase):

    def test_all_visible_faces_use_the_world_clock(self):
        for make, name, yaw, scale in (
            (west.clock_end, "ws_terminus", 90, 2),
            (lambda m: hall_roof.clock_pair(m, -834), "booking_arrivals", 90, 1),
            (lambda m: hall_roof.clock_pair(m, -834), "booking_departures", -90, 1),
            (square.terminal, "sq_terminus", -90, 1),
            (luggage.arrivals, "ll_arrivals", -90, 1),
        ):
            with self.subTest(name=name):
                m = District()
                make(m)
                records = [dict(re.findall(r'"(\w+)" "([^"]*)"', e)) for e in m.entities]
                clock, = [r for r in records if r.get("targetname") == name]
                # The street view also contains both sides of the hall
                # clock. Associate each controller with its own axle.
                axle = tuple(map(float, clock["origin"].split()))
                face, = [r for r in records if dial.DIAL in r.get("model", "") and
                         math.isclose(math.dist(axle, map(float, r["origin"].split())), 4*scale)]
                self.assertEqual(clock["classname"], "rpm_wall_clock")
                self.assertEqual(float(face.get("modelscale", 1)), scale)
                self.assertEqual((float(face["angles"].split()[1])-yaw) % 360, 0)
                x, y, z = map(float, face["origin"].split())
                angle = math.radians(yaw)
                dx, dy = math.cos(angle), math.sin(angle)
                self.assertEqual((float(clock["dial_yaw"])+90-yaw) % 360, 0)
                # Do not clip the needle, back weight or pin through the face,
                # each other, or the inside of the cover at any rotation.
                last = -1
                for field, key, near, far in (
                    ("hour_hand", dial.HOUR, -.34, .34),
                    ("minute_hand", dial.MINUTE, -.35, .83),
                ):
                    prop, = [r for r in records if r.get("targetname") == clock[field]]
                    self.assertEqual(prop["classname"], "prop_dynamic_override")
                    self.assertIn(foundry.path(key), prop["model"])
                    self.assertEqual(prop["solid"], "0")
                    self.assertEqual(float(prop.get("modelscale", 1)), scale)
                    a, b, c = map(float, prop["origin"].split())
                    self.assertEqual(c, z)
                    self.assertAlmostEqual((a-x)*dy-(b-y)*dx, 0)
                    centre = ((a-x)*dx+(b-y)*dy)/scale
                    self.assertGreater(centre+near, last+.05)
                    last = centre+far
                self.assertLess(last, 1.95)

    def test_zero_scale_cannot_leave_half_a_clock(self):
        m = District()
        with self.assertRaises(ValueError):
            dial.clock(m, "fail", (0,0,0), 0, scale=0)
        self.assertFalse(m.entities)


if __name__ == "__main__":
    unittest.main()
