"""Clearances and attachments on the inbound platform."""
import re
import unittest

from architecture import District
import foundry
import west


def fittings(m, key):
    return [dict(re.findall(r'"(\w+)" "([^"]*)"', e)) for e in m.entities
            if '"model" "' in e and key in e]


def point(prop):
    return tuple(float(v) for v in prop['origin'].split())


class Commuter(unittest.TestCase):
    def setUp(self):
        self.m = District()
        west.rolling_stock(self.m)

    def test_grab_rail_does_not_close_the_aisle(self):
        m = self.m
        self.assertFalse(fittings(m, 'traincar_bars001'))
        start, = (e for e in m.entities if '"info_player_start"' in e)
        x, y, _ = point(dict(re.findall(r'"(\w+)" "([^"]*)"', start)))
        posts = fittings(m, foundry.path('coach_rail'))
        self.assertEqual(len(posts), 2)
        self.assertEqual(foundry.COMPOUND_HULLS['coach_rail'], 4)
        self.assertIn(foundry.PREFIX+'coach_rail.phy', foundry.files(['coach_rail']))
        seats = fittings(m, 'traincar_seats001')
        for s, rail in zip((-1, 1), sorted(posts, key=point)):
            self.assertEqual(rail['classname'], 'prop_static')
            self.assertEqual(rail['solid'], '6')
            self.assertEqual(rail['angles'], '0 180 0' if s > 0 else '0 0 0')
            u, v, z = point(rail)
            self.assertEqual(z, 0)
            # Collision centre one unit outboard, rail radius 1.1.
            self.assertGreater(s*(u-x)+1-1.1, 16)
            self.assertLess(abs(v-y), 320)
            for pitch in (-190, -63, 63, 190):
                self.assertIn((x+s*43, v+pitch, z), [point(seat) for seat in seats])

    def test_pendant_terminates_at_shell(self):
        sockets = fittings(self.m, foundry.path('coach_socket'))
        self.assertEqual(len(sockets), 2)
        lamps = [point(e) for e in fittings(self.m, 'light_domelight02_on')]
        for socket in sockets:
            self.assertEqual(socket['solid'], '0')
            x, y, z = point(socket)
            self.assertIn((x, y, z), lamps)
            ceilings = [z0 for x0, y0, z0, x1, y1, z1 in self.m._boxes
                        if x0 < x < x1 and y0 < y < y1 and z0 > z]
            self.assertAlmostEqual(min(ceilings)-z, 24)
