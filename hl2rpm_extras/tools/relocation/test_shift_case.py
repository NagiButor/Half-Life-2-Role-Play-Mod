"""The station luggage shares a frame with the parcel room, not its contents."""
import re
import unittest
from architecture import District
import build_campaign
import hall
import shift_case as case
import tailor_case


class ShiftLuggage(unittest.TestCase):
    def test_take_and_repeat_opening_have_distinct_handoffs(self):
        text = case.studio_text()
        self.assertIn('$bodygroup "timecard"', text)
        self.assertNotIn(tailor_case.ITEM, text)
        self.assertEqual(text.count("$lod "), 2)
        self.assertIn('$collisionmodel "base.smd"', text)
        for seq in ("fetch","check"):
            body = text.split('$sequence "'+seq+'"')[1].split('\n}',1)[0]
            cues = re.findall(r'event 1004 (\d+) "([^"]+)"',body)
            self.assertEqual(cues,[("1","DoorHandles.Unlocked3"),
                                   (str(len(case.MOTION)-8),"DoorHandles.Locked1")])
            self.assertEqual(('event 1100 %d "FireUser1"'%case.CONTACT) in body, seq=="fetch")
        self.assertEqual(text.count("FireUser1"),1)
        self.assertFalse(set(case.FILES).intersection(tailor_case.FILES))
        self.assertEqual(set(case.PALETTE),set(tailor_case.PATCHES))
        self.assertIn(case,build_campaign.LOCAL_PROPS)

    def test_latch_is_closed_before_the_next_use(self):
        angles = [tailor_case.pose(i) for i in case.MOTION]
        self.assertEqual(angles[0],angles[-1])
        self.assertEqual(angles,angles[::-1])
        for n in (-2,0,2):
            self.assertEqual(case.MOTION[case.CONTACT+n],tailor_case.FRAMES)
        self.assertLess(angles[case.CONTACT][1], -1.57)
        self.assertGreater(case.RESET, (len(angles)-1)/tailor_case.FPS)

    def test_real_model_and_use_target_share_a_mount(self):
        d = District()
        hall.waiting(d)
        def entity(name):
            text, = (s for s in d.entities if '"targetname" "'+name+'"' in s)
            return text,dict(re.findall(r'"([^"]+)" "([^"]*)"',text))
        source, prop = entity("ws_left_case")
        self.assertEqual(prop["classname"],"prop_dynamic")
        self.assertEqual(prop["model"],case.MODEL+".mdl")
        self.assertEqual(prop["body"],"1")
        self.assertIn("SetBodyGroup",source)
        self.assertEqual(prop["solid"],"0")
        _,use = entity("wq_bag")
        self.assertEqual(use["classname"],"func_button")
        self.assertEqual(use["sounds"],"0")
        self.assertEqual(use["spawnflags"],"1025")
        self.assertGreaterEqual(float(use["wait"]),case.RESET-.001)
        x,y,z = map(float,prop["origin"].split())
        self.assertAlmostEqual(z,-tailor_case.Z0*case.SCALE,2)
        self.assertEqual(tuple(map(float,use["origin"].split()[:2])), (x,y))
        self.assertNotIn("wq_clasp", "".join(d.entities))
