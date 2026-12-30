"""As-built checks at the crossing, including the daylight opening."""
import math
import re
import unittest

from architecture import District, axes, dot, unit
import crossing_house as site
from foundry import path, used, files, PREFIX
from keeper_drawing import EAST, FRONT, REAR, WEST, HOLE, rafters, roof


def entities(m):
    for raw in m.entities:
        yield dict(re.findall(r'^\t"([^"]+)" "([^"]+)"', raw, re.MULTILINE))


class Crossing(unittest.TestCase):
    def test_complete_cover_except_broken_tiles(self):
        def area(points):
            return abs(sum(x*v-y*u for (x,y),(u,v) in zip(points,points[1:]+points[:1])))/2

        sheets = list(roof())
        # An independent footprint of the union of both wings. Counting
        # both rectangles in full here would miss a double roof above the
        # valley. Count only the projection beyond the west eave.
        l,r,a,b = HOLE
        self.assertEqual(sum(area(points) for _,points in sheets),
                         264*376 + 224*232 - (r-l)*(b-a))
        for pitch,points in sheets:
            if pitch != FRONT:
                continue
            self.assertTrue(all(s<=l for s,t in points) or all(s>=r for s,t in points)
                            or all(t<=a for s,t in points) or all(t>=b for s,t in points))
        for t in range(117):
            for p in (FRONT,REAR):
                self.assertEqual(p.point(96-t,t), WEST.point(-20+p.side*t,16+t))
        braces = [(s,end) for pitch,s,end in rafters() if pitch==FRONT and l<s<r]
        self.assertEqual(len(braces),3)
        for s,end in braces:
            self.assertGreater(end,b)

    def test_roof_courses_run_downhill_on_both_axes(self):
        for pitch in (EAST,WEST,FRONT,REAR):
            n = unit((0, .75*pitch.side, 1) if pitch.wing else (.75*pitch.side, 0, 1))
            _,u,v = axes(site.tile(pitch),n,())
            def sample(axis,s,r):
                a,b,c,k,d = map(float,axis.replace("[","").replace("]","").split())
                pt = site.p(*pitch.point(s,r))
                return dot((a,b,c),pt)/d+k
            self.assertAlmostEqual(math.remainder(sample(v,0,0),512),0,delta=.01)
            self.assertAlmostEqual(sample(u,0,96),sample(u,0,0),delta=.01)
            self.assertAlmostEqual(sample(v,0,96)-sample(v,0,0),120/.1875,delta=.01)
            self.assertAlmostEqual(sample(v,-84,96),sample(v,41,96),delta=.01)

    def test_stock_leaves_clear_the_finished_posts(self):
        m = District()
        site.openings(m)
        hinged = {e["targetname"]:e for e in entities(m)
                  if e["classname"]=="prop_door_rotating"}
        self.assertEqual(set(hinged), {"kp_front","kp_yard"})
        for name,center,yaw,opened in (("kp_front",(-68,75),-90,2),
                                       ("kp_yard",(223,84),-180,0)):
            leaf = hinged[name]
            self.assertEqual(leaf["model"],"models/props_c17/door01_left.mdl")
            self.assertEqual(int(leaf["spawnpos"]), opened)
            self.assertEqual(int(leaf["returndelay"]), -1)
            self.assertEqual(int(leaf["spawnflags"]),8192)  # use closes, unlocked
            x,y,z = map(float,leaf["origin"].split())
            _,angle,_ = map(float,leaf["angles"].split())
            self.assertEqual(yaw,angle)
            self.assertAlmostEqual(x-24*math.sin(math.radians(angle)),site.X+center[0])
            self.assertAlmostEqual(y+24*math.cos(math.radians(angle)),site.Y+center[1])
            self.assertGreater(z-54,site.Z+24)
            self.assertLess(z+54,site.Z+24+site.HEAD-4.2)

    def test_fittings_and_physics(self):
        m = District()
        site.furnish(m)
        fitted = list(entities(m))
        books = [e for e in fitted if "/binder" in e.get("model","")]
        self.assertEqual(len(books),5)
        self.assertTrue(all(e["classname"]=="prop_physics" for e in books))
        self.assertEqual([e["model"] for e in fitted if e["classname"]=="prop_ragdoll"],
                         ["models/props_c17/furnituremattress001a.mdl"])
        bed,mat = [e for e in fitted if any(name in e.get("model","")
                     for name in ("furniturebed001a","furnituremattress001a"))]
        self.assertEqual(bed["angles"],mat["angles"])
        self.assertEqual(bed["origin"].split()[:2],mat["origin"].split()[:2])
        self.assertEqual(len(m._lights),2)
        for name in ("keeper_exchange","keeper_elbow","keeper_valve"):
            self.assertIn(path(name),m.props)
        wrappers = set(files(["keeper_exchange"]))
        for skin in ("joinery","walnut","newsprint","oxidised","zinc","enamel"):
            self.assertIn("materials/"+PREFIX+skin+".vmt",wrappers)

    def test_frames_and_broken_sash(self):
        m = District()
        site.shell(m)
        site.openings(m)
        site.covering(m)
        windows = [e for e in entities(m) if e.get("classname")=="func_breakable"]
        self.assertEqual(len(windows),8)
        for e in windows:
            x,y,z = map(float,e["origin"].split())
            self.assertNotEqual(y-site.Y,-162.5)
            self.assertEqual(e["material"],"0")
        keys = used({"models":m.props})
        self.assertEqual(set(keys), {"keeper_case","keeper_eye","keeper_door",
                                    "keeper_eaves","keeper_escape"})
        payload = set(files(keys))
        for key in keys:
            self.assertIn(path(key),payload)
        for key in ("earthenware","keeper_brick","sleeper","joinery"):
            self.assertIn("materials/"+PREFIX+key+".vmt",payload)
        self.assertNotIn("materials/"+PREFIX+"keeper_brick.vmt",set(files(["keeper_eye"])))


if __name__ == "__main__":
    unittest.main()
