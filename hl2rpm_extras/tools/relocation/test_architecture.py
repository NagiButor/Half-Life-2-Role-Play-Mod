"""Source construction invariants. These tests don't need an SDK installation."""
import math
import re
import tempfile
import unittest
from pathlib import Path

from architecture import District, axes, fit, out, sides
from build_campaign import check
from west import western_station


class Geometry(unittest.TestCase):
    def test_separate_details_and_solids(self):
        level = District()
        level.structural((-10, -64, -4), (10, 64, 0), sides(top="concrete/floor"))
        level.trim((-12, -64, 0), (-10, 64, 2), "metal/sill")
        level.finish()
        self.assertEqual((len(level.solids), len(level.entities), level.detail_count), (1, 1, 1))
        self.assertIn('"classname" "func_detail"', level.entities[0])
        with self.assertRaises(ValueError):
            level.trim((-12, -64, 0), (-10, 64, 2), "metal/second")
        with self.assertRaises(KeyError):
            sides(under="typo")

    def test_stone_replaces_the_plaster_at_every_window(self):
        from architecture import SILL, window_cuts
        import landing
        import chemist
        self.assertEqual(window_cuts([(10, 28, 17, 55)], (-5, 5, 0, 91)),
                         [(-5, 5, 0, 91), (10, 28, 17-SILL, 55)])

        for shell, windows, counter in (
                (landing.north_wing, landing.HALL_WINDOWS+landing.UPPER_WINDOWS, ()),
                (chemist.fabric, chemist.CASEMENT+chemist.FLATS, chemist.COUNTER)):
            level = District()
            shell(level)
            for y, frames in ((-4, windows), (140, counter)):
                for lo, hi, bottom, top in frames:
                    # Check three samples across the light. A decorative
                    # stone must never have a coincident structural face.
                    for x in (lo+.5, (lo+hi)*.5, hi-.5):
                        stops = [h for a, b, z, c, d, h in level._boxes
                                 if a < x < c and b < y < d and z < bottom]
                        self.assertEqual(max(stops), bottom-SILL, (x, y, bottom))

    def test_signed_faces_and_invalid_solids(self):
        level = District()
        level.prism("yz", ((0, 12), (0, 0), (24, 0)), -1, 1, "stone/rib")
        with self.assertRaises(ValueError):
            level.prism("yz", ((0, 0), (12, 7), (24, 0), (12, 34)), -1, 1, "stone/rib")
        with self.assertRaises(ValueError):
            level.brush((1, 1, 3), (1, 2, 5), "zero")
        with self.assertRaises(ValueError):
            level.entity("light", (1, 2, math.inf))

    def test_fit_and_orientation(self):
        face = [(-64, 0, 64), (64, 0, 64), (64, 0, 128), (-64, 0, 128)]
        name, u, v = axes(fit("station/sign", 512, 256), (0, 1, 0), face)
        self.assertEqual((name, u, v), ("station/sign", "[-1 0 0 256] 0.25", "[0 0 -1 0] 0.25"))

    def test_crop_uses_the_full_image_period_on_every_wall(self):
        from architecture import fitted_panel, PANEL_RECTS
        from surface_check import Face, panel_bleed

        def map_uv(desc):
            x, y, z, offset, scale = map(float, desc.replace("[", "").replace("]", "").split())
            return x/scale, y/scale, z/scale, offset
        for mat, (w, h, left, top, right, bottom) in PANEL_RECTS.items():
            for i, (x, y) in enumerate(((1, 0), (0, -1), (-1, 0), (0, 1))):
                verts = [(2026-y*u, -1842+x*u, z) for u, z in
                         ((0, -42), (52, -42), (52, 61), (0, 61))]
                _, u, v = axes(fitted_panel(mat), (x, y, 0), verts)
                f = Face(i, "world", mat, (x, y, 0), 0, verts,
                         map_uv(u)+map_uv(v), (w, h))
                self.assertFalse(panel_bleed([f]), (mat, u, v))
                uv = [f.at(p) for p in verts]
                self.assertAlmostEqual(uv[0][0] % w, left+(2 if w == 128 else 3), delta=.4)
                self.assertAlmostEqual(uv[2][1] % h, top+(2 if w == 128 else 3), delta=.4)
                # A full fitted image would expose the unpainted strip.
                _, u, v = axes(fit(mat, w, h), (x, y, 0), verts)
                f.uv = map_uv(u)+map_uv(v)
                self.assertEqual(len(panel_bleed([f])), 1)

    def test_multiple_actions_from_same_event(self):
        level = District()
        level.entity("logic_relay", (0, 0, 12),
                     events=[out("OnTrigger", "gate", "Open"), out("OnTrigger", "sound", "PlaySound")])
        self.assertEqual(level.entities[0].count('"OnTrigger"'), 2)

    def test_compile_diagnostics(self):
        for log in ("**** leaked ****", "1 degenerate faces", "Error! prop_static using model x",
                    "Can't load model models/absent.mdl", "Brush 314: no visible sides"):
            with self.assertRaises(RuntimeError):
                check("test", log)
        check("test", "Setting up ray-trace acceleration structure... Done\n0 degenerate faces")

    def test_traction_feed_clears_occupied_rooms_and_the_roof(self):
        from square import station_square
        level = station_square()
        ropes = {}
        for ent in level.entities:
            kv = dict(re.findall(r'"(origin|NextKey|Slack|targetname|classname)"\s+"([^"]*)"', ent))
            if kv.get("classname") in ("move_rope", "keyframe_rope"):
                ropes[kv["targetname"]] = kv

        def end(key):
            return tuple(map(float, ropes[key]["origin"].split()))

        # The cabinet faces the van lane. The outer pin turns the feeder
        # towards the span beyond the building, keeping the centre clear.
        for i in range(3):
            start, turn = f"sq_plant_{i}", f"sq_stay_{i}"
            self.assertEqual(ropes[start]["NextKey"], turn)
            a, b = end(start), end(turn)
            # Even a taut two-segment V can drop only this far from
            # the chord, using the full length including spare cable.
            length = math.dist(a, b)
            slack = float(ropes[start]["Slack"])
            sag = .5 * math.sqrt((length+slack)**2-length**2)
            # Convert perpendicular distance to a vertical margin at
            # fixed y. The roof pitch is linear between ridge and eave.
            drop = sag*math.hypot(1, (b[2]-a[2])/(b[1]-a[1]))
            for y, z in ((-1854, 459), (-1692, 346)):
                t = (y-a[1])/(b[1]-a[1])
                self.assertGreater(a[2]+t*(b[2]-a[2])-drop, z+8)
        # The municipal public address lines pass over the live overhead
        # at both crossings. Allow a full metre of clearance even when
        # all spare length is concentrated at one point.
        for i in range(2):
            feed, end_pin = f"sq_riser_{i}", f"sq_dispatch_{i}"
            self.assertEqual(ropes[feed]["NextKey"], end_pin)
            a, b = end(feed), end(end_pin)
            self.assertEqual(b[:2], (505, -584))
            length = math.dist(a, b)
            slack = float(ropes[feed]["Slack"])
            sag = .5 * math.sqrt((length + slack)**2 - length**2)
            drop = sag * math.hypot(1, (b[2]-a[2])/(b[1]-a[1]))
            for wire in ("sq_b2_1", "sq_b2_2"):
                _, y, z = end(wire)
                t = (y-a[1]) / (b[1]-a[1])
                self.assertGreater(a[2]+t*(b[2]-a[2])-drop, z+40)
        self.assertEqual(ropes["sq_stay_0"]["NextKey"], "sq_traction")
        a, b = end("sq_stay_0"), end("sq_traction")
        t = (260-a[0])/(b[0]-a[0])
        self.assertGreater(a[1]+t*(b[1]-a[1]), -1524)
        self.assertIn("city27/rail/rx_yard", level.materials)

    def test_window_two_copies_face_the_passenger_and_leave_the_use_trace_open(self):
        from hall import writing_slope
        level = District()
        writing_slope(level)
        self.assertEqual(len(level.entities), 5)
        brushes = [e for e in level.entities if '"classname" "func_brush"' in e]
        self.assertEqual(len(brushes), 4)
        self.assertTrue(all('"solidity" "1"' in e for e in brushes))
        for name in ("open", "issued", "amended"):
            copy, = (e for e in brushes if f'"targetname" "ws_copy_{name}"' in e)
            self.assertIn('"StartDisabled" "1"', copy)
            face, = re.findall(r'(?m)"material" "city27/rail/entry_'+name+r'"\s+"uaxis" "([^"]+)"', copy)
            self.assertTrue(face.startswith("[0 -1 0 "), face)
        self.assertEqual(sum('"targetname" "ws_stamp"' in e for e in level.entities), 1)

    def test_station_is_repeatable_and_standalone(self):
        with tempfile.TemporaryDirectory() as tmp:
            file = Path(tmp)/"c27_station.vmf"
            report = western_station().write(file)
            data = file.read_text(encoding="ascii")
            self.assertEqual(data.count('"classname" "info_player_start"'), 1)
            self.assertIn('"classname" "sky_camera"', data)
            self.assertIn('"classname" "func_movelinear"', data)
            self.assertNotIn("rpm_gate_", data)
            # The receiver model already contains the offset to the hook.
            # The station keeps just one handset for the two street phones.
            phones = {}
            for prop in re.findall(r'(?ms)^entity\s*\{(.*?)^\}', data):
                kv = dict(re.findall(r'"(model|origin|angles|solid|targetname|classname)"\s+"([^"]+)"', prop))
                model = kv.get("model", "")
                # Walk from the stair landing to within use range of the call button.
                # Allow a 16 HU player hull and another 20 for furniture near the aisle.
                if kv.get("classname", "").startswith("prop_") and kv.get("solid", "6") != "0":
                    x, y, z = map(float, kv["origin"].split())
                    self.assertFalse(abs(x+511) < 36 and -1090 < y < -862 and -5 < z < 80,
                                     f"{model} blocks the payphone walk-up at {kv['origin']}")
                if kv.get("targetname") == "ws_payphone":
                    self.assertEqual(kv["origin"], "-511 -1116 51")
                if "/payphone" in model:
                    phones.setdefault(model.split("/")[-1], []).append((kv["origin"], kv["angles"]))
            self.assertEqual(len(phones["payphone001a.mdl"]), 2)
            self.assertEqual(len(phones["payphone_reciever001a.mdl"]), 1)
            self.assertIn(phones["payphone_reciever001a.mdl"][0], phones["payphone001a.mdl"])
            self.assertIn("city27/rail/west", report["materials"])
            self.assertEqual(report, western_station().write(file))
            self.assertEqual(data, file.read_text(encoding="ascii"))


if __name__ == "__main__":
    unittest.main()
