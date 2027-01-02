"""Enclosure, bearing faces and passable width of the booking hall."""
import re
import unittest
from unittest.mock import Mock

from architecture import District
from forecourt import STEP, NORTH
import foundry
import hall
import hall_roof as roof
import square
import west


class BookingHall(unittest.TestCase):
    def test_light_well_crosses_the_street_boundary(self):
        for entry, height, parts in (
            (hall.FRONT, 224, [(-600, hall.FRONT, 960, -512)]),
            (STEP, 218, [(-992,STEP+8,992,NORTH), (-576,NORTH,576,STEP+854)]),
        ):
            with self.subTest(entry=entry):
                m = Mock()
                gross = 0
                for l,a,r,b in parts:
                    roof.slab(m, entry, (l,a), (r,b), height, "stone")
                    gross += (r-l)*(b-a)
                area = 0
                centre = entry+roof.AXIS
                for call in m.structural.call_args_list:
                    (l,a,z),(r,b,h),_ = call.args
                    self.assertEqual((z,h), (roof.SOFFIT,height))
                    self.assertTrue(r <= -roof.HALF or l >= roof.HALF or
                                    b <= centre-roof.DEPTH or a >= centre+roof.DEPTH)
                    area += (r-l)*(b-a)
                self.assertEqual(gross-area, 4*roof.HALF*roof.DEPTH)
                with self.assertRaises(ValueError):
                    roof.slab(m, entry, (0,entry), (360,centre), height, "stone")
        m = Mock()
        roof.rear_sky(m,NORTH,1272)
        mid, = [call.args[:2] for call in m.structural.call_args_list
                if call.args[0][0] < 0 < call.args[1][0]]
        self.assertGreater(mid[0][2], roof.PANE+4)
        self.assertEqual(mid[0][2], roof.COVER)
        self.assertLess(mid[0][0], -roof.HALF)
        self.assertGreater(mid[1][0], roof.HALF)

    def test_suspended_clock_and_glass_share_the_centre(self):
        for entry in (hall.FRONT, STEP):
            m = District()
            roof.lantern(m, entry)
            bodies = [dict(re.findall(r'"(model|origin|solid)" "([^"]*)"', e))
                      for e in m.entities]
            crown, = [b for b in bodies if b.get("model") == foundry.path("booking_lantern")]
            x,y,z = map(float, crown["origin"].split())
            self.assertEqual((x,y,z),(0,entry+roof.AXIS,roof.SOFFIT))
            self.assertEqual(z+88, roof.PANE)
            self.assertEqual(crown["solid"], "0")
            self.assertEqual([s for s in m.materials if s.startswith("glass/")],
                             ["glass/glasswindowbreak070a"])
            cases = [tuple(map(float, b["origin"].split())) for b in bodies
                     if "trainstation_clock001" in b.get("model","")]
            self.assertEqual(len(cases),2)
            for cx,cy,cz in cases:
                self.assertAlmostEqual(abs(cy-y)-2, 3.32)
                self.assertEqual((cx,cz),(x,z-15))
            self.assertAlmostEqual(sum(cy-y for _,cy,_ in cases),0)

    def test_three_dressed_returns_at_each_bearing(self):
        for back,lo,hi in ((STEP,(111,200,7,STEP-26),(115,202,10,STEP-31)),
                           (0,(21,168,22,-32),(28,168,17,-25))):
            m = Mock()
            hall.batter(m,back,lo,hi,hall.STONE)
            faces, materials, spacing = m.polyhedron.call_args.args
            self.assertEqual(len(faces),6)
            self.assertLessEqual(spacing,4)
            # The visible bevels run between distinct courses. Only
            # surfaces buried under the shaft can be untextured.
            for face,mat in zip(faces[-3:],materials[-3:]):
                self.assertEqual({p[2] for p in face},{lo[0],hi[0]})
                self.assertEqual(mat.name,hall.STONE)
                self.assertTrue(mat.align)
        with self.assertRaises(ValueError):
            hall.batter(District(),0,(41,8,8,4),(32,8,7,6),hall.STONE)

    def test_platform_sightline_has_no_duplicate_gate(self):
        m = District()
        square.wicket_view(m, STEP+838)
        view = "".join(m.entities)
        self.assertNotIn('"classname" "func_door"',view)
        self.assertNotIn("ws_reader",view)
        self.assertNotIn("ws_control_gate",view)
        self.assertTrue(any("platforms" in key for key in m.materials))

    def test_return_finishes_at_stone_not_at_world_seam(self):
        m = District()
        west.landing_finish(m)
        courses = sorted(m._boxes, key=lambda b:b[2])
        self.assertEqual([(b[2],b[5]) for b in courses],
                         [(0,37),(37,42),(42,116),(116,122)])
        casing = District()
        west.parcel_jamb(casing)
        pier = min(casing._boxes, key=lambda b:(b[1],b[2]))
        for b in courses:
            self.assertEqual(b[3], pier[0])
            self.assertTrue(pier[1] < b[1] < b[4] < pier[4])

    def test_parcel_arch_lands_on_both_piers(self):
        m = District()
        west.parcel_jamb(m)
        boxes = sorted(m._boxes, key=lambda b:b[2])
        jambs, lintel = sorted(boxes[:2]), boxes[2]
        self.assertEqual(jambs[0][5],lintel[2])
        self.assertEqual(jambs[1][5],lintel[2])
        self.assertEqual((jambs[0][1],jambs[1][4]),(lintel[1],lintel[4]))
        gate, = (dict(re.findall(r'"(origin|solid|angles)" "([^"]+)"', e))
                 for e in m.entities if foundry.path("booking_gate") in e)
        x,y,z = map(float,gate["origin"].split())
        self.assertEqual((y-55.5, y+55.5), (jambs[0][4],jambs[1][1]))
        self.assertEqual(z+133,lintel[2])
        self.assertTrue(lintel[0]+3 < x < lintel[3]-5)
        self.assertEqual(float(gate["angles"].split()[1]),90)
        self.assertEqual(gate["solid"],"6")
        self.assertEqual(foundry.COMPOUND_HULLS["booking_gate"],3)
