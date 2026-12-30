"""Survey and assembly checks on the same displacement sheet used by Hammer."""
import math
import re
import unittest

from east_fields import (BED, DITCH, DUST, GATE, LANE, MILL, OUTLETS, PAVING,
                         RAIL, ROAD, SITES, YARD, ground)
from architecture import District
from east_basin import skyline
from east_cuts import siding
from east_gate import inspection, PIVOT, Y
from east_road import line, walking
from terrain import curve


def elements(district):
    for raw in district.entities:
        yield dict(re.findall(r'"([^"]+)" "([^"]+)"', raw))


class EasternRoad(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.map = District()
        cls.g = ground(cls.map)

    def test_camber_and_tyre_lines_keep_their_phase_around_bends(self):
        sheets = [s for s in self.map.solids if PAVING in s]
        self.assertGreater(len(sheets), 20)
        prev = None
        for sheet in sheets:
            self.assertIn('"uaxis" "[1 0 0 512] 0.5"', sheet)
            self.assertIn('"vaxis" "[0 -1 0 0] 0.5"', sheet)
            # V is world based. The two far rows share both the offset
            # and the wear mask. Compare the actual serialized values.
            rows = [re.findall(r'"row\d+" "([^"]+)"', sheet.split(field,1)[1].split("}",1)[0])
                    for field in ("offsets", "distances", "alphas")]
            if prev:
                self.assertEqual(prev, [r[0] for r in rows])
            prev = [r[-1] for r in rows]
        self.assertLessEqual(sum(f'"{DUST}"' in doc for doc in self.map.solids), 96)

    def test_works_entrance_and_reserved_streets(self):
        self.assertEqual(OUTLETS["t10"][0], GATE)
        self.assertEqual(OUTLETS["t13"][1], curve(OUTLETS["t13"][0], MILL))
        self.assertEqual(OUTLETS["t14"][0], curve(OUTLETS["t14"][1], ROAD))
        for x in (RAIL, RAIL+100):
            for y in range(YARD-120,YARD+121,30):
                self.assertAlmostEqual(self.g.height(x,y), BED, delta=.5)
        for x,y,z,w,d in SITES.values():
            self.assertAlmostEqual(self.g.height(x,y),z,delta=1)
            for a in (-w+80,w-80):
                for b in (-d+80,d-80):
                    self.assertAlmostEqual(self.g.height(x+a,y+b), z, delta=1)

    def test_screen_and_trestle_foundations(self):
        from quarry_siding import LADDER
        from quarry_drawing import BAY_LEG, SPANS, seat, station
        # Only the bottom rung and its dismount need a flat landing.
        for x in (LADDER[0]-16,LADDER[0],LADDER[0]+16):
            for y in (LADDER[1],-2741):
                self.assertAlmostEqual(self.g.height(x,y),LADDER[2]-2,delta=.5)
        self.assertGreater(self.g.height(12012,-2698),346)
        for j,h in SPANS:
            for side in (-1,1):
                x,y,z=seat(j,h,side)
                base=int(self.g.height(x,y))-54
                for a in (-23,0,23):
                    for b in (-24,0,24):
                        u,v,_=station(j,a,side*BAY_LEG+b)
                        self.assertLess(base,self.g.height(u,v)-4)
                        self.assertLess(self.g.height(u,v),z-2)

    def test_physical_grade_on_main_and_two_alternative_paths(self):
        for route,begin,end,swap,limit in ((ROAD,-12384,13240,True,.12),
                                             (LANE,RAIL,-20,False,.18),
                                             (MILL,27,13624,False,.3),
                                             (DITCH,-10240,5280,True,.21)):
            last = None
            for t in range(begin,end,24):
                x,y = t,curve(t,route)
                if swap:
                    x,y = y,x
                z = self.g.height(x,y)
                if last:
                    u,v,h = last
                    self.assertLess(abs(z-h), math.hypot(x-u,y-v)*limit,(x,y,z))
                last = x,y,z

    def test_nodes_follow_bsp_skin_and_keep_off_cars(self):
        m = District()
        walking(m,self.g)
        nodes = [tuple(map(float,e["origin"].split())) for e in elements(m)
                 if e["classname"] == "info_node"]
        self.assertGreater(len(nodes),450)
        self.assertEqual(len(nodes),len(set(nodes)))
        for x,y,z in nodes:
            self.assertAlmostEqual(z,self.g.height(x,y)+6,delta=1)
            if -11660 < y < -11097:
                self.assertGreater(abs(x-(GATE-111)),80)

    def test_sky_room_stays_clear_of_camera_and_under_displacement_limit(self):
        sky = skyline(District(), -6212)
        with self.assertRaises(ValueError):
            sky.height(0,0)
        self.assertLess(sky.height(1180,0), -5500)
        self.assertLess(self.g.count + sky.count, 1024)

    def test_wagons_stay_on_both_gauges(self):
        m = District()
        siding(m,self.g)
        trains = [e for e in elements(m) if "props_trainstation/" in e.get("model","")]
        track = sorted(tuple(map(int,e["origin"].split())) for e in trains
                       if "traintrack" in e["model"])
        self.assertEqual(len(track),3)
        x,y,z = track[1]
        self.assertEqual(track,[(x,y+n,z) for n in (-1024,0,1024)])
        intact = [e for e in trains if "boxcar" in e["model"] and "damaged" not in e["model"]]
        self.assertEqual(len(intact),8)
        for e in intact:
            a,b,h = map(int,e["origin"].split())
            self.assertEqual(abs(x-a),96)
            self.assertEqual(h,z+(8 if a>x else 10))
            for foot in (-35,35):
                for off in (-128,128):
                    self.assertAlmostEqual(self.g.height(a+foot,b+off),z-6,delta=.8)

    def test_matching_housings_and_power_spans(self):
        m = District()
        inspection(m)
        line(m,self.g)
        ents = list(elements(m))
        gates = {e["targetname"]:e for e in ents
                 if e.get("targetname") in ("es_vehicle","es_control_gate")}
        for key,x,y in (("es_vehicle",GATE,Y),("es_control_gate",GATE+320,Y+4)):
            self.assertEqual(gates[key]["classname"],"prop_dynamic")
            self.assertEqual(list(map(int,gates[key]["origin"].split())),[x,y,PIVOT])
        eyes = [e for e in ents if e["classname"]=="npc_combine_camera"]
        self.assertEqual(len(eyes),1)
        eye = eyes[0]
        self.assertEqual(eye["checkpoint"], "1")
        u,v,h = map(int, eye["origin"].split())
        self.assertLess(abs(u-(GATE+320)),28)
        self.assertLess(math.hypot(u-GATE-320, v-Y), int(eye["innerradius"]))
        self.assertGreater(h-PIVOT, 125)
        ropes = {e["targetname"]:e for e in ents if e["classname"].endswith("_rope")}
        self.assertFalse(any(e.get("NextKey") == "" for e in ropes.values()))
        links = [e["NextKey"] for e in ropes.values() if "NextKey" in e]
        self.assertEqual(len(set(ropes)-set(links)),6)
        self.assertEqual(len(links),len(set(links)))
        self.assertLessEqual(set(links),set(ropes))


if __name__ == "__main__":
    unittest.main()
