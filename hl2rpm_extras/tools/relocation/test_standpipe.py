"""The dry handle still turns. Story events determine pressure and inventory."""
import math
from pathlib import Path
import re
from tempfile import TemporaryDirectory
import unittest

from architecture import District
from foundry import COMPOUND_HULLS, PREFIX, files, path
import nine
import water_jet as jet


def records(m):
    for raw in m.entities:
        yield dict(re.findall(r'^\t"([^"]+)" "([^"]+)"',raw,re.MULTILINE))


class Column(unittest.TestCase):
    def test_revolving_handle_and_separate_supply(self):
        m = District()
        nine.standpipe(m)
        tagged = {v["targetname"]:v for v in records(m) if "targetname" in v}
        tap, grip = tagged["n9_tap"], tagged["n9_lever"]
        self.assertEqual(tap["classname"],"func_rot_button")
        self.assertEqual(int(tap["spawnflags"]),1024+64)
        self.assertEqual((grip["parentname"], grip["origin"]),("n9_tap", tap["origin"]))
        self.assertEqual(grip["solid"],"0")
        self.assertEqual(tagged["n9_spill"]["spawnflags"],"16")
        stream = tagged["n9_stream"]
        self.assertEqual(stream["classname"],"prop_dynamic")
        self.assertEqual(stream["StartDisabled"],"1")
        self.assertEqual(stream["rendermode"],"1")
        self.assertLess(int(stream["renderamt"]),128)
        self.assertEqual(stream["solid"],"0")
        col, = [v for v in records(m) if v.get("model")==path("water_pillar")]
        x,y,z = map(float,col["origin"].split())
        a,b,h = map(float,stream["origin"].split())
        self.assertEqual((a,b),(x,y-14))
        self.assertAlmostEqual(h-z-jet.LENGTH,2.82)
        # No unconditional Hammer connection or free object on the dry lever.
        raw, = [r for r in m.entities if '"targetname" "n9_tap"' in r]
        self.assertNotIn("n9_fill",raw)
        self.assertNotIn("n9_stream",raw)
        self.assertNotIn("rpm_water","\n".join(m.entities))

    def test_spreading_front_and_break(self):
        fall = (jet.speed(jet.LENGTH)-jet.SPEED)/jet.GRAVITY
        for i in range(jet.RINGS):
            self.assertEqual(jet.frame(i,0),(0.,0.,0.))
            self.assertAlmostEqual(jet.frame(i,fall)[2],-jet.section(i))
            self.assertAlmostEqual(jet.frame(i,jet.OPEN_TIME+fall)[2],-jet.LENGTH)
        frames = math.ceil((jet.OPEN_TIME+fall)*jet.FPS)
        self.assertLess(.13+frames/jet.FPS,1.82)
        for i in range(frames+1):
            t = i/jet.FPS
            pts = [jet.frame(k,t) for k in range(jet.RINGS)]
            self.assertEqual(pts,sorted(pts,key=lambda a:-a[2]))
            self.assertAlmostEqual(-pts[0][2],jet.travelled(t-jet.OPEN_TIME))
            self.assertAlmostEqual(-pts[-1][2],jet.travelled(t))
            self.assertLess(max(math.hypot(x,y) for x,y,z in pts),.21)

    def test_sources_keep_the_same_skeleton_across_lods(self):
        with TemporaryDirectory() as home:
            d = Path(home)
            def author(k,skip=None):
                path = d/("jet"+k+".smd")
                rings = [f"0 1 0 {-jet.section(i):.6f} 1 0 0 0 0"
                         for i in range(jet.RINGS) if i!=skip]
                path.write_text("triangles\n"+"\n".join(rings)+"\nend\n",encoding="ascii")
                return path
            lods = [author(k) for k in ("","_1","_2")]
            mode, anim = jet.rig(d,"jet")
            self.assertNotIn("staticprop",mode)
            self.assertIn('"pour"',anim)
            for src in lods:
                vertices = src.read_text().split("triangles\n")[1].splitlines()[:-1]
                self.assertEqual([int(v.split()[0]) for v in vertices],list(range(1,jet.RINGS+1)))
            self.assertEqual((d/"closed.smd").read_text(),jet.skeleton([0.]))
            author("_1",5)
            with self.assertRaisesRegex(ValueError,"Lost rim"):
                jet.rig(d,"jet")

    def test_wagon_and_fittings_ship_independently(self):
        self.assertEqual(COMPOUND_HULLS["water_cistern"],2)
        for model,skins,collision in (
            ("water_cistern",("bowser","well_blue","zinc","enamel","oxidised"),True),
            ("water_pillar",("armour","socle","well_blue","zinc","enamel","oxidised"),True),
            ("water_handle",("well_blue","enamel","zinc"),False),
            ("water_crook",("enamel","oxidised","zinc"),False),
            ("water_jet",("rill",),False),
        ):
            manifest = set(files([model]))
            self.assertEqual(PREFIX+model+".phy" in manifest,collision)
            for mat in skins:
                self.assertIn("materials/"+PREFIX+mat+".vmt",manifest)
        m = District()
        nine.street(m)
        at = [v["origin"] for v in records(m) if v.get("model")
              in (path("water_cistern"),"models/props_vehicles/trailer002a.mdl")]
        self.assertEqual(len(at),2)
        self.assertEqual(at[0],at[1])


if __name__=="__main__":
    unittest.main()
