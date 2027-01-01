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


class EndGlazing(unittest.TestCase):
    @staticmethod
    def frame(width=600, track_clearance=276):
        from types import SimpleNamespace

        def sheet(y, x0, x1, low):
            return SimpleNamespace(model="world", normal=(0, 1 if y < 0 else -1, 0),
                                   verts=[(x0, y, low), (x1, y, low),
                                          (x1, y, 604), (x0, y, 604)])

        # Far walls on the same sightline cannot hide a missing flashing.
        return SimpleNamespace(faces=lambda: [
            sheet(-512, -600, width, 224), sheet(-576, -600, 600, 224),
            sheet(1536, -600, 600, track_clearance)])

    def test_shed_needs_its_own_closure_and_open_tracks(self):
        self.assertEqual(west.inspect_shed(self.frame())["track_openings"], 2)
        with self.assertRaisesRegex(ValueError, "Daylight gap"):
            west.inspect_shed(self.frame(width=560))
        with self.assertRaisesRegex(ValueError, "Train entrance"):
            west.inspect_shed(self.frame(track_clearance=0))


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

    def test_mobile_baggage_uses_the_same_ticket_as_the_scale(self):
        import west_bond
        m = self.m
        west_bond.impounded_cart(m)
        slip, = fittings(m, foundry.path('claim_tag'))
        self.assertIn((point(slip), slip['angles']),
                      [(point(case), case['angles']) for case in fittings(m, 'suitcase001a')])
        self.assertEqual(slip['solid'], '0')
        self.assertEqual(foundry.COMPOUND_HULLS['parcel_scale'], 3)
        for k in ('claim_tag', 'parcel_scale'):
            for ext in ('vtf', 'vmt'):
                self.assertIn('materials/'+foundry.PREFIX+'weighbill.'+ext, foundry.files([k]))
        self.assertNotIn('materials/'+foundry.PREFIX+'weighbill.vtf', foundry.files(['coach_socket']))
        for key in ('kin_scales', 'kin_list'):
            ent, = [e for e in m.entities if f'"targetname" "{key}"' in e]
            self.assertIn('"classname" "func_button"', ent)
            self.assertIn('"responsecontext" "rpm_document:', ent)
        cart, wheel = fittings(m, 'pushcart01a')
        for e in (cart, wheel):
            self.assertEqual(e['classname'], 'prop_dynamic_override')
            self.assertEqual(e['solid'], '6')

    def test_waiting_bays_leave_both_tracks_accessible(self):
        # Project bounds onto the central island. Reserve a 64 HU
        # corridor about each node line, and a full transverse lane at
        # four crossovers for turning a cart and for an NPC to give way.
        m = District()
        west.waiting_island(m)
        extents = {'clock01': (14, 7), 'bench_indoor001a': (16, 43),
                   'parcel_scale': (27, 22.1), 'bill_column': (37, 37),
                   'trashcan_indoor001b': (18, 18), 'benchoutdoor01a': (12, 49),
                   'pushcart01a': (27, 45)}
        props = [p for p in fittings(m, '.mdl') if p.get('solid') == '6']
        self.assertTrue(props)
        for p in props:
            model, = [k for k in extents if p['model'].endswith(k+'.mdl')]
            x, y, _ = point(p)
            u, v = extents[model]
            self.assertGreaterEqual(119-abs(x)-u, 32)
            for lane in (395, 567, 938, 1188):
                self.assertGreaterEqual(abs(y-lane)-v, 32)
        for row in (292, 752):
            pair = [p for p in props if 'bench_indoor001a' in p['model'] and point(p)[1] == row]
            self.assertEqual(len(pair), 2)
            left, right = sorted(pair, key=point)
            self.assertEqual((left['angles'], right['angles']), ('0 180 0', '0 0 0'))
            self.assertTrue(0 < point(right)[0]-point(left)[0]-32 <= 4)

    def test_span_terminal_eyes_overlap_the_cleats(self):
        m = District()
        west.viaduct(m)
        self.assertFalse(fittings(m, 'pole_384connection001a'))
        wire, = fittings(m, 'cable_1152connection001b')
        self.assertEqual(wire['solid'], '0')
        u, v, w = point(wire)
        poles = sorted(fittings(m, 'pole_448connection002b'), key=point)
        self.assertEqual(len(poles), 2)
        for s, prop in zip((-1, 1), poles):
            x, y, z = point(prop)
            eye = u+s*576
            self.assertLess(abs(x-eye), 4)
            self.assertEqual(v, y)
            self.assertTrue(any(a < x < d and b < y < e and z-224 == f
                                for a, b, c, d, e, f in m._boxes))
            for h, offset in ((w-61, 17), (w+60, 138)):
                self.assertEqual(h, z+offset)
                self.assertTrue(any(a < eye < d and b < y-18 < y+18 < e and c < h < f
                                    for a, b, c, d, e, f in m._boxes))
