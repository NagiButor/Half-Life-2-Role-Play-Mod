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


class Gallery(unittest.TestCase):
    def setUp(self):
        self.m = District()
        west.concourse(self.m)
        west.gallery_stairs(self.m)
        west.wayfinding(self.m)

    def test_only_the_slip_at_eye_level_can_be_read(self):
        board, = fittings(self.m, foundry.path("duty_board"))
        x, y, z = point(board)
        self.assertEqual(board["solid"], "0")
        paper, = (e for e in self.m.entities if '"targetname" "ws_tally"' in e)
        self.assertIn('"classname" "func_button"', paper)
        self.assertIn('"spawnflags" "1025"', paper)
        self.assertIn('"responsecontext" "rpm_document:', paper)
        self.assertEqual(paper.lower().count('"material" "city27/rail/entry_tally"'), 1)
        u, v, w = point(dict(re.findall(r'"(\w+)" "([^"]*)"', paper)))
        self.assertEqual((v, w), (y, z))
        self.assertGreater(u-x, 1.96)  # finished board
        self.assertLess(u-x, 3.28)  # spring
        # Walking west at y=-375 stops the standing hull against the desk.
        # Use the measured eye position, outside the collision mesh.
        eye = (-894.625, -375, 266.03125)
        self.assertLess(sum((a-b)**2 for a, b in zip((u, v, w), eye)), 80**2)

    def test_radiator_tails_share_the_body_and_fade(self):
        stoves = sorted(fittings(self.m, "furnitureradiator001a"), key=point)
        tails = sorted(fittings(self.m, foundry.path("heating_return")), key=point)
        self.assertEqual(len(stoves), 2)
        self.assertEqual(len(tails), len(stoves))
        for body, tail in zip(stoves, tails):
            self.assertEqual(body["angles"], "0 -90 0")
            self.assertEqual(tail["angles"], "0 0 0")
            self.assertEqual((body["solid"], tail["solid"]), ("6", "0"))
            for attr in ("origin", "fademindist", "fademaxdist"):
                self.assertEqual(body[attr], tail[attr])
            x, y, z = point(tail)
            for dz, wall in ((13.79, 12), (-13.69, 10)):
                self.assertTrue(any(a < x-39.95 < b and c == y+wall and low < z+dz < high
                                    for a, c, low, b, _, high in self.m._boxes))

    def test_rail_on_both_returns(self):
        m = self.m
        bays = sorted(fittings(m, foundry.path('baluster')), key=point)
        self.assertTrue(bays)
        self.assertIn(foundry.PREFIX+'baluster.phy', foundry.files(['baluster']))
        edges = []
        for panel in bays:
            self.assertEqual(panel['classname'], 'prop_static')
            self.assertEqual(panel['solid'], '6')
            self.assertEqual(panel['angles'], '0 0 0')
            x, y, z = point(panel)
            edges.append((x-96, x+96))
            for offset in (-92, 0, 92):
                # All three circular feet sit entirely on the toe plate.
                self.assertTrue(any(a <= x+offset-3.5 and x+offset+3.5 <= b
                                    and c <= y-3.5 and y+3.5 <= d and top == z
                                    for a, c, _, b, d, top in m._boxes))
            for a, c, base, b, d, top in m._boxes:
                if top <= z or base >= z+47 or b <= x-96 or a >= x+96:
                    continue
                self.assertTrue(d <= y-3.5 or c >= y+3.5, (point(panel), a, c, base))
        for (_, left), (right, _) in zip(edges, edges[1:]):
            self.assertEqual(left, right)
        self.assertLessEqual(edges[0][0], -664)
        self.assertGreaterEqual(edges[-1][1], 664)


class Commuter(unittest.TestCase):
    def setUp(self):
        self.m = District()
        west.rolling_stock(self.m)

    def test_posts_and_door_have_lead_ins_for_an_off_centre_walker(self):
        from unittest.mock import patch
        m = District()
        with patch.object(m, "prism", wraps=m.prism) as swept:
            west.rolling_stock(m)
        car = min(map(point, fittings(m, "passengercar001")), key=lambda p: p[1])
        x, y = car[0]+1, car[1]
        # At least 7 HU of lateral play either side of a standing player.
        # No straight lips facing passengers walking in either direction.
        guides = [c.args[1] for c in swept.call_args_list
                  if c.args[0] == "xy" and c.args[4] == west.CLIP and c.args[2] == 0]
        self.assertEqual(len(guides), 10)
        for hand in (-1, 1):
            side = [[(hand*(u-x), v) for u, v in poly] for poly in guides
                    if hand*(poly[0][0]-x) > 0]
            for centre in [y-190, y-63, y+63, y+190, y-320]:
                ring, = (p for p in side if min(v for _, v in p) < centre < max(v for _, v in p))
                lip = min(d for d, _ in ring)
                self.assertGreaterEqual(lip, 16+7)
                # Cover the upright or jamb with the inner edge, not the ramp.
                self.assertLess(lip, 28 if centre == y-320 else 23.9)
                self.assertLess(min(v for d, v in ring if d == lip), centre)
                self.assertGreater(max(v for d, v in ring if d == lip), centre)
                for sign in (-1, 1):
                    reach = max(sign*(v-centre) for d, v in ring if d == lip)
                    self.assertTrue(any(d > lip and sign*(v-centre)-reach >= 4*(d-lip)
                                        for d, v in ring))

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
