"""Build and placement contracts shared by the two sides of West Station."""
from pathlib import Path
import re
import tempfile
import unittest
from unittest.mock import patch

from architecture import CLIP, District
from build_campaign import light_options, check_prop_lighting
import foundry
import hall
import square


def buildings():
    for build in (square.terminal, hall.street_front):
        m = District()
        build(m)
        yield m


class Workshop(unittest.TestCase):
    def test_pocket_door_and_letter_boxes(self):
        m = District()
        square.kiosk(m)
        gate, = [s for s in m.entities if '"targetname" "sq_news_door"' in s]
        self.assertIn('"rpm_lock_level" "25"', gate)
        self.assertIn('"rpm_lock_owner" "c27_lev"', gate)
        rack, = [s for s in m.entities if '"targetname" "sq_letter_boxes"' in s]
        self.assertIn('"classname" "func_button"', rack)
        self.assertIn('props/mailboxwood01a', rack.lower())
        self.assertEqual(rack.count('solid\n'), 1)

    def test_inlays_are_a_partition_not_an_overlay(self):
        from unittest.mock import Mock
        m = Mock()
        for axis in (False, True):
            m.trim.reset_mock()
            square.paving(m, 2, 18, [(2, 5), (7, 9), (12, 18)],
                          67, 88, -52, -47, "road", along_x=axis)
            cells = [call.args for call in m.trim.call_args_list]
            self.assertEqual([getattr(mat[0], "name", mat[0]) for a, b, mat, lm in cells],
                             [square.PAINT, "road", square.PAINT, "road", square.PAINT])
            prev = 2
            for a, b, mat, lm in cells:
                self.assertEqual((a[2], b[2]), (-52, -47))
                self.assertEqual((a[int(axis)], b[int(axis)]), (67, 88))
                self.assertEqual(a[int(not axis)], prev)
                self.assertLess(prev, b[int(not axis)])
                prev = b[int(not axis)]
            self.assertEqual(prev, 18)
        for spans in ([(5, 7), (6, 9)], [(6, 6)], [(-1, 4)], [(4, 19)]):
            with self.assertRaises(ValueError):
                square.paving(m, 0, 18, spans, 3, 4, 0, 3, "road")

    def test_crossing_continues_across_the_track_bed(self):
        finishes = [square.stop_line((-51, y0), (82, y1), square.CROSSINGS)
                    for y0, y1 in ((-1166, -1160), (-1160, -1150))]
        self.assertEqual(*finishes)
        self.assertEqual(finishes[0].name, square.PAINT)
        self.assertFalse(finishes[0].rotate)
        self.assertTrue(square.stop_line((1511, 142), (1521, 411)).rotate)

    def test_exchange_survey_from_both_sides_of_the_glass(self):
        from forecourt import PLOTS, WALK
        from labour_exchange import AXIS, DEPTH, FRONT, exchange
        plot, = [plot for plot in PLOTS if plot[0] == FRONT]
        _, side, family, count, _, centre, pitch, *_ = plot
        self.assertEqual((side, family, count, centre), ("north", "ministry", 5, 2))
        self.assertEqual(AXIS, FRONT[0]-(centre+.5)*pitch)
        for distance in (0, 1376):
            m = District()
            exchange(m, WALK, distance, distant=bool(distance))
            for hand, model in ((1, "remittance"), (-1, "register_case")):
                ent, = [e for e in m.entities if foundry.path(model) in e]
                self.assertIn('"classname" "prop_static"', ent)
                self.assertIn(f'"origin" "{AXIS+hand*pitch} {DEPTH+distance+4} {WALK}"', ent)
                self.assertIn(f'"solid" "{0 if distance else 6}"', ent)
                self.assertTrue(foundry.PROFILES[model][2])
            self.assertNotIn("prop_terminal", "".join(m.entities))
            if distance:
                self.assertFalse(m._boxes)
                self.assertFalse(any("move_rope" in e for e in m.entities))

        for key, vmt in (("remittance", "shutter"), ("register_case", "dispatch"),
                         ("register_case", "newsprint")):
            wrapper = "materials/"+foundry.PREFIX+vmt+".vmt"
            self.assertIn(wrapper, foundry.files([key]))
            self.assertNotIn(wrapper, foundry.files(["register_arm"]))

    def test_envelope(self):
        # A second generation must make the same BSP/graph revision.
        with tempfile.TemporaryDirectory() as folder:
            for first, second in zip(buildings(), buildings()):
                a, b = (Path(folder)/n for n in ('a.vmf', 'b.vmf'))
                report = first.write(a)
                self.assertEqual(report, second.write(b))
                self.assertEqual(a.read_bytes(), b.read_bytes())
                keys = foundry.used(report)
                for shared in ('porch', 'marquise', 'latch', 'fan112', 'fan87', 'baluster'):
                    self.assertIn(shared, keys)
                # Don't install a dormant collision proxy for a decorative model.
                pak = set(foundry.files(keys))
                for key, (_, lod, blocks) in foundry.PROFILES.items():
                    self.assertTrue(0 < lod[0] < lod[1])
                    for part in foundry.PARTS:
                        self.assertEqual(foundry.PREFIX+key+part in pak, key in keys)
                    self.assertEqual(foundry.PREFIX+key+'.phy' in pak, key in keys and blocks)
                self.assertEqual('materials/'+foundry.ROSE+'.vmt' in pak, 'apron' in keys)
                self.assertEqual('materials/'+foundry.PREFIX+'dressing.vmt' in pak,
                                 bool({'dressing_case', 'field_tray', 'return_hatch', 'issue_standard'} & set(keys)))
        self.assertEqual(list(foundry.files([])), [])
        with self.assertRaises(KeyError):
            foundry.path('unregistered')

    def test_glazing_and_trim_are_lit(self):
        with tempfile.TemporaryDirectory() as out:
            folder = Path(out)
            foundry.wrappers(folder)
            for name in foundry.files(['apron', 'bill_column']):
                if not name.endswith('.vmt'):
                    continue
                data = (folder/name).read_text().lower()
                self.assertNotIn('$selfillum', data)
                self.assertNotIn('unlitgeneric', data)
                self.assertIn('$basetexture', data)
                if name.endswith('west_union.vmt'):
                    self.assertIn('$color2', data)
        for quality in ('draft', 'final'):
            flags = light_options(quality, ['fan87'])
            self.assertNotIn("-fast", flags)
            for flag in ('-StaticPropPolys', '-StaticPropLighting'):
                self.assertIn(flag, flags)

    def test_vertex_streams_survive_packing(self):
        import io
        import struct
        import zipfile

        self.assertNotIn("-fast", light_options("draft", [], static_count=1))
        header = struct.pack("<6I16x", 2, 0, 4, 4, 1, 1)
        black = header + struct.pack("<3I16x4x", 0, 1, 68)
        with zipfile.ZipFile(io.BytesIO(), "w") as pak:
            with self.assertRaisesRegex(ValueError, "sp_hdr_0"):
                check_prop_lighting(pak, 1, "draft")
            pak.writestr("sp_hdr_0.vhv", black)
            self.assertEqual(check_prop_lighting(pak, 1, "draft"), {"hdr": 1})
            with self.assertRaisesRegex(ValueError, "sp_0.vhv"):
                check_prop_lighting(pak, 1, "final")
            pak.writestr("sp_0.vhv", black)
            self.assertEqual(check_prop_lighting(pak, 1, "final"), {"hdr": 1, "ldr": 1})
            pak.writestr("sp_hdr_1.vhv", header + struct.pack("<3I16x4x", 0, 1, 72))
            with self.assertRaisesRegex(ValueError, "range"):
                check_prop_lighting(pak, 2, "draft")

    def test_window_visibility(self):
        from surface_check import Map
        from unittest.mock import MagicMock
        # Retain the generator's actual targets and the panel pairing.
        m, _ = buildings()
        count = 0
        entities = []
        for e in m.entities:
            if '"classname" "func_areaportalwindow"' in e:
                count += 1
                e = e.replace('entity\n{', 'entity\n{\n"portalnumber" "' + str(count) + '"')
            if '"classname" "func_brush"' in e and 'ws_screen_' in e:
                e = e.replace('entity\n{', 'entity\n{\n"model" "*' + str(count+1) + '"')
            if 'ws_screen_' not in e:
                continue
            # BSP entity blocks have no nested VMF solid/side keys.
            entities.append(e.split("solid\n")[0]+"\n}\n")
        self.assertEqual(count, 3)
        data = b"".join(e.encode() for e in entities)
        bsp = MagicMock(spec=Map)
        bsp.read.return_value = data
        areas = [(0, 0), (3, 0), (3, 3)]
        portals = [(i+1, other, (j*3+i)*4, 4, 0)
                   for j, other in enumerate((2, 1)) for i in range(3)]
        points = [(x, square.STEP+depth, z)
                  for left, right, depth, base in ((-381, -207, 13, 49), (-112, 112, 19, 32),
                                                   (207, 381, 25, 49))
                  for x, z in ((left, base), (left, 180), (right, 180), (right, base))]*2
        bsp.rows.side_effect = lambda i, fmt: iter({20: areas, 21: portals, 41: points}[i])
        self.assertEqual(foundry.inspect_arcade(bsp, square.STEP)["areas"], [1, 2])
        # One wrong return winding can expose the other two bays.
        points[-1], saved = points[0], points[-1]
        with self.assertRaisesRegex(ValueError, "Incorrect portal cut"):
            foundry.inspect_arcade(bsp, square.STEP)
        points[-1] = saved
        portals[-1] = (3, 1, 0, 0, 0)
        with self.assertRaisesRegex(ValueError, "Bad opening"):
            foundry.inspect_arcade(bsp, square.STEP)
        portals[-1] = (17, 1, 0, 4, 0)
        with self.assertRaisesRegex(ValueError, "Unsealed"):
            foundry.inspect_arcade(bsp, square.STEP)

    def test_black_proxy_shadow_fails_gate(self):
        from types import SimpleNamespace as Face
        from surface_check import Map
        mats = (foundry.ROSE, 'metal/metaldoor001a', 'glass/glasswindow008a')
        sample = [Face(mat=tex, normal=(0, -1, 0), index=i, verts=[(0, square.STEP, 185)])
                  for i, tex in enumerate(mats)]
        with patch('surface_check.Map', spec=Map) as read:
            m = read.return_value
            m.faces.return_value = sample
            m.irradiance.side_effect = lambda i: [0, 0, 1] if i == 2 else [1, 1, 1]
            with self.assertRaisesRegex(ValueError, 'Dark station windows'):
                foundry.inspect_frontage('ignored.bsp', square.STEP)
            m.irradiance.side_effect = None
            m.irradiance.return_value = [0, 1, 2]
            report = foundry.inspect_frontage('ignored.bsp', square.STEP)
            self.assertEqual(report['doors'], dict(luxels=3, black=1, median=1))
            with self.assertRaisesRegex(ValueError, 'No HDR samples'):
                foundry.inspect_frontage('ignored.bsp', square.STEP+16)

    def test_doors_and_sidewalks(self):
        for m, y, approach in zip(buildings(), (square.STEP, hall.FRONT), (-1, 1)):
            def get(cls):
                return [e for e in m.entities if '"classname" "'+cls+'"' in e]
            self.assertEqual(len(get('func_button')), 1)
            self.assertIn('ChangeLevel', get('func_button')[0])
            self.assertEqual(len(get('trigger_changelevel')), 1)
            arrival = get('info_target')[0]
            self.assertIn(f'"origin" "0 {y+approach*118} 5"', arrival)
            handle, = (e for e in get('prop_static') if foundry.path('latch') in e)
            self.assertIn('"solid" "0"', handle)
            self.assertIn(f'"origin" "0 {y} 0"', handle)
        for side in (-1, 1):
            m = District()
            hall.street_steps(m, square.STEP, side)
            m.finish()
            geometry = '\n'.join(m.entities)
            self.assertEqual(geometry.count(foundry.path('return_rail')), 2)
            # One continuous player ramp per side. The southern edge
            # and both rail bases are outside its clear width.
            ramps = [s for s in geometry.split('solid\n') if CLIP in s]
            self.assertEqual(len(ramps), 1)
            pts = re.findall(r'\((-?\d+) (-?\d+) (-?\d+)\)', ramps[0])
            self.assertIn((str(992*side), str(square.STEP-288), '0'), pts)
            self.assertIn((str(1076*side), str(square.STEP-165), '-36'), pts)


    def test_cases_face_the_street_and_flank_the_public_hall(self):
        m = District()
        square.terminal(m)
        sashes = [e for e in m.entities if foundry.path("parcel_light") in e]
        self.assertEqual(len(sashes), 4)
        for x in (-928, 928):
            y = square.STEP
            for z in (42, 230):
                self.assertEqual(sum(f'"origin" "{x} {y} {z}"' in s for s in sashes), 1)
            # Solid stops at the transom. No transparent seam between
            # the rectangular panes and the radial grille.
            self.assertIn((x-43, y, 106, x+43, y+2, 110), m._boxes)
            for a, b, lo, c, d, hi in m._boxes:
                if b <= y+70 < d and a <= x < c:
                    self.assertFalse(lo < 80 < hi, "blind parcel room")
        rack, = [e for e in m.entities if '/shelfunit01a.mdl"' in e]
        self.assertIn('"angles" "0 180 0"', rack)
        self.assertIn('"origin" "-928 1165 0"', rack)
        flat = [e for e in m.entities if '/suitcase001a.mdl"' in e
                and re.search(r'"angles" "0 -?\d+ 90"', e)]
        self.assertEqual(len(flat), 4)
        for e in flat:
            u, v, z = map(float, re.search(r'"origin" "([^"]+)"', e)[1].split())
            self.assertLess(abs(u+928)+16.7, 37.78)
            self.assertLess(v+11.2, 1165+7.5)
            self.assertIn(round(z-6.09, 2), (42.24, 59.81, 77.06))

    def test_chemist_return_has_one_moving_target(self):
        from chemist import glass_drawer
        from facades import Elevation
        m = District()
        glass_drawer(Elevation(m, (-878, -1712, square.WALK), "north"))
        case, = [e for e in m.entities if foundry.path("return_hatch") in e]
        self.assertIn('"classname" "prop_static"', case)
        self.assertIn('"origin" "-1635 -1712 -42"', case)
        self.assertIn('"lightingorigin" "rx_case_light"', case)
        pull, = [e for e in m.entities if '"parentname" "rx_slot"' in e]
        self.assertIn(foundry.path("vial_press"), pull)
        self.assertIn('"origin" "-1635 -1672 3"', pull)
        self.assertIn('"solid" "0"', pull)
        button, = [e for e in m.entities if '"classname" "func_button"' in e]
        self.assertIn('"targetname" "rx_slot"', button)
        self.assertIn('"origin" "-1635 -1675 3"', button)
        self.assertIn('"movedir" "0 270 0"', button)
        self.assertIn('"lip" "7"', button)
        self.assertEqual(button.count('solid\n'), 2)
        faces = re.findall(r'"material" "([^"]+)"', button)
        self.assertEqual(len(faces), 12)
        self.assertEqual(set(f.lower() for f in faces), {"tools/toolsnodraw"})
        price, = [e for e in m.entities if '"targetname" "rx_deposit"' in e]
        self.assertIn('"StartDisabled" "1"', price)
        self.assertIn("city27/rail/refund", price)

    def test_post_office_fixtures_and_night_route(self):
        m = District()
        square.kiosk(m)
        x, y = square.NEWS
        floor = square.WALK

        def fixture(suffix, cls="prop_dynamic_override"):
            row, = [e for e in m.entities if f'/{suffix}.mdl"' in e]
            self.assertIn(f'"classname" "{cls}"', row)
            a, b, z = map(float, re.search(r'"origin" "([^"]+)"', row)[1].split())
            return a-x, b-y, z-floor

        # Bounds measured from the stock meshes. A sideways mattress
        # fouls the walking line between the shutter and the rest point.
        u, v, z = fixture("furnituremattress001a")
        self.assertAlmostEqual(z-3.2, 3)
        self.assertTrue(41 <= -u-18.9 < -u+18.9 <= 85)
        self.assertTrue(-134 <= v-37.6 < v+37.6 <= -51)
        self.assertIn('"angles" "0 0 0"', next(e for e in m.entities if "mattress" in e))
        self.assertAlmostEqual(fixture("chair_stool01a")[2]+2.2, 0)
        self.assertEqual(fixture("west_sorting_frame", "prop_static"), (0, -143, 43))
        for model, half_height in (("cashregister01a", 12.2), ("desklamp01", 9)):
            u, v, z = fixture(model)
            self.assertAlmostEqual(z-half_height, 43)
            self.assertLess(abs(u), 42)
        _, v, z = fixture("rail_sock", "prop_static")
        self.assertEqual(v, 104)
        self.assertAlmostEqual(z+1.96, 40)
        # The pocket must cover the entire clear opening and move
        # towards the street, leaving the sleeping space unobstructed.
        door, = [e for e in m.entities if '"targetname" "sq_news_door"' in e]
        self.assertIn('"movedir" "0 90 0"', door)
        slide = 70 - int(re.search(r'"lip" "(-?\d+)"', door)[1])
        self.assertGreaterEqual(slide-3, 48)
        pull, = [e for e in m.entities if foundry.path("pocket_pull") in e]
        self.assertIn('"parentname" "sq_news_door"', pull)
        self.assertIn('"solid" "0"', pull)
        pivot, start, h = map(float, re.search(r'"origin" "([^"]+)"', pull)[1].split())
        self.assertEqual((pivot-x, h-floor), (99, 44))
        # Full inside escutcheon must stay within the opening. The
        # closed and open positions each leave room for fingers.
        self.assertGreater(start-y-2.33, -122+2)
        self.assertLess(start-y+slide+2.33, -58-2)

    def test_bridge_posts_and_clear_stair_width(self):
        # The mounting points used in the Blender model are relative to
        # the first riser. One pipe should return over the whole landing.
        for x in square.VIADUCT_STAIRS:
            m = District()
            square.flyover_steps(m, x)
            geom = '\n'.join(m.entities)
            self.assertEqual(geom.count(foundry.path("bridge_rail")), 2)
            for u in (x-52, x+52):
                self.assertIn(f'"origin" "{u} -407 -42"', geom)
            clips = [s for s in geom.split("solid\n") if '"tools/toolsclip"' in s]
            self.assertEqual(len(clips), 10)
            for s in clips:
                edges = [float(q) for q in re.findall(r"\((-?[0-9.]+) ", s)]
                self.assertTrue(edges)
                self.assertGreaterEqual(min(abs(u-x) for u in edges), 50.5)
            self.assertEqual(len([s for s in geom.split("solid\n") if CLIP in s]), 2)

    def test_twin_passages_and_a_single_shop_crawl(self):
        import underpass
        m = District()
        underpass.courts(m)
        base = underpass.WALK

        def occupied(x, y, feet, height):
            return any(x+16 > a and x-16 < c and y+16 > b and y-16 < d
                       and base+feet+height > low and base+feet < top
                       for a, b, low, c, d, top in m._boxes)
        for sign in (-1, 1):
            for y in range(380, 558, 8):
                self.assertFalse(occupied(sign*1741, y, 0, 72))
            for u in range(1940, 2052, 8):
                if 1982 <= u <= 2010:
                    self.assertTrue(occupied(sign*u, 225, 0, 72))
                if sign < 0:
                    self.assertFalse(occupied(-u, 225, 0, 36))
        for y in (204, 256):
            self.assertFalse(occupied(-1996, y, 0, 36))
            self.assertTrue(occupied(1996, y, 0, 36))
        for target in ("sq_pull", "sq_fuse", "sq_bandage", "sq_winding"):
            self.assertEqual(sum(f'"targetname" "{target}"' in e for e in m.entities), 1)
        door, = [e for e in m.entities if '"targetname" "sq_winding"' in e]
        self.assertIn('"movedir" "-90 0 0"', door)
        self.assertIn('"wait" "-1"', door)
        geom = '\n'.join(m.entities)
        self.assertEqual(geom.count(foundry.path("viaduct_bow")), 2)
        self.assertEqual(geom.count(foundry.path("bridge_vent")), 6)
        self.assertEqual(geom.count(foundry.path("winding_gear")), 1)
        self.assertEqual(geom.count(foundry.path("dressing_case")), 1)
        self.assertIn('"OnOpen" "sq_arm,SetAnimation,switch,0,-1"', door)
        tray, = [e for e in m.entities if '"targetname" "sq_cover"' in e]
        self.assertIn('"classname" "func_door_rotating"', tray)
        self.assertIn('"distance" "96"', tray)
        self.assertIn('"wait" "-1"', tray)
        self.assertIn('"parentname" "sq_cover"', geom)
        self.assertEqual(geom.count(foundry.path("field_tray")), 1)
        self.assertIn("models/props_citizen_tech/firetrap_button01a.mdl", geom)
        self.assertIn("models/props_citizen_tech/firetrap_buttonpad.mdl", geom)
        self.assertNotIn("props/doorbutton002a", geom)
        self.assertIn('"texture" "decals/decalsigndanger001c"', geom)

    def test_tram_gardens_preserve_the_crossing_and_sight_lines(self):
        import tram_gardens as g
        from math import dist
        from forecourt import WALK, STEP, seen_from_hall
        m = District()
        g.gardens(m, WALK)
        square.initial_paths(m)
        rear = District()
        seen_from_hall(rear, STEP-1328)
        near = "\n".join(m.entities)
        far = "\n".join(rear.entities)
        self.assertEqual(near.count(foundry.path("bill_column")), 1)
        self.assertEqual(far.count(foundry.path("bill_column")), 1)
        self.assertIn(foundry.PREFIX+"bill_column.phy", set(foundry.files(["bill_column"])))
        self.assertIn(f'"origin" "{g.PAPER[0]} {g.PAPER[1]-1328} {WALK}"', far)
        # The two tram gardens and the new tree beside the west taxi rank.
        self.assertEqual(far.count("tree_deciduous_01a-lod"), 3)
        self.assertIn(f'"origin" "-378 {601-1328} {WALK+9.55}"', far)
        self.assertEqual(near.count("handrail_64decoration001a"), 24)
        self.assertNotIn("handrail_64decoration001a", far)
        for bed in g.GARDENS:
            # Every joint corresponds to a manufactured length of 64 HU.
            for a, b in g.pairs(g.perimeter(bed, 0)):
                length = dist(a, b)
                self.assertAlmostEqual(length, g.RUN*round(length/g.RUN), delta=.2)
            self.assertEqual(len(list(g.ironwork(bed))), 12)
            for x, _ in g.perimeter(bed, -6):
                self.assertGreater(abs(x), 200)
        for x, y, h in m._nodes:
            if h > 90:
                continue
            self.assertGreater(dist(g.PAPER, (x, y)), 53)
            for bed in g.GARDENS:
                corners = g.perimeter(bed, -6)
                self.assertFalse(min(u for u, v in corners)-16 <= x <= max(u for u, v in corners)+16
                                 and min(v for u, v in corners)-16 <= y <= max(v for u, v in corners)+16)
        for x, y, yaw in g.SEATS:
            self.assertFalse(any(abs(x-u) < (66 if yaw == -90 else 29) and
                                 abs(y-v) < (29 if yaw == -90 else 66)
                                 for u, v, h in m._nodes if h < 50))

    def test_passenger_deck_clearances(self):
        import west
        m = District()
        west.ground(m)
        west.rolling_stock(m)
        west.checkpoint(m)
        # The rail trench is exactly [-368, -224] and ends at -16.
        plates = [(a, b, x, y) for a, b, low, x, y, z in m._boxes
                  if low < 0 and z == 0 and a <= -295 < x and y > -16 and b < 172]
        self.assertEqual(sorted(plates), [(-368, -16, -224, 56), (-368, 56, -224, 172)])
        castings = [e for e in m.entities if '/handrail_64decoration001a.mdl"' in e]
        self.assertEqual(len(castings), 5)
        for e in castings:
            x, y, z = map(float, re.search(r'"origin" "([^"]+)"', e)[1].split())
            base = round(z-18.94)
            self.assertAlmostEqual(z-18.94, base, places=2)
            cap, = [(b, end) for a, b, lo, c, end, hi in m._boxes
                    if a == x-2 and c == x+2 and lo == base+37 and hi == base+40]
            self.assertLessEqual(cap[0], y-32.11)
            self.assertGreaterEqual(cap[1], y+32.11)
            if x < -295:
                self.assertGreaterEqual(cap[0], 96)
            if abs(x) == 63:
                self.assertEqual(base, 1)
                self.assertTrue(-283 <= cap[0] and cap[1] <= -150)

    def test_concourse_prop_mounts_and_queue(self):
        from collections import Counter
        m = District()
        hall.ticket_hall(m)
        items = [dict(re.findall(r'"(model|origin|angles|solid)" "([^"]+)"', e))
                 for e in m.entities if '"classname" "prop_static"' in e]
        counts = Counter(it['model'] for it in items)
        for part, count in (("pier", 8), ("teller", 3), ("jamb", 4)):
            self.assertEqual(counts[foundry.path(part)], count)
        mounts = set()
        brackets = set()
        for it in items:
            x, y, z = map(float, it["origin"].split())
            side = 1 if it["angles"] == "0 0 0" else -1
            if it["model"] == foundry.path("pier"):
                mounts.add((x, y+13*side, z+184))
                self.assertEqual(it["solid"], "6")
            elif it["model"].endswith("/ceiling_arch001a.mdl"):
                brackets.add((x, y-48*side, z+53))
            elif it["model"].endswith("/trashcan_indoor001b.mdl"):
                # A 32-wide hull must fit along the walk from the phones.
                self.assertGreater(abs(y+921), 17.1+32)
        self.assertEqual(len(mounts), 8)
        self.assertEqual(mounts, brackets)
        self.assertNotIn("wood/woodwall002a", m.materials)
        # No raised decorative strips across either walking line.
        self.assertNotIn("tile/tilefloor008a", m.materials)


if __name__ == '__main__':
    unittest.main()
