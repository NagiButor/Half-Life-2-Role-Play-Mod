"""Loading gauge, cuts in the hillside and model export at the gravel works."""
import math
import re
import unittest

from architecture import District
from foundry import files, path, PROFILES, PREFIX, used
from quarry_drawing import (BAYS, BAY_LEG, DX, DY, RISE, RUN, SHAFT, SHOES,
                            SOLE, SPANS, TRUSS_DEPTH, WEST_GAP, YAW, inlet_point, seat, station)
import quarry_siding as site


def entities(m):
    for text in m.entities:
        yield dict(re.findall(r'^\t"([^"]+)" "([^"]*)"',text,re.MULTILINE))


class Quarry(unittest.TestCase):
    def test_tip_clearance(self):
        # The west bay is only 192 HU off the centre of a wider freight
        # car on the next rail. Check the footings and the raised chute.
        x,y=SHAFT
        self.assertEqual(x,13884-96)
        self.assertGreater(SHOES[0]-19,54)
        self.assertGreater(192-SHOES[0]-19,67)
        self.assertGreater(SOLE+187,154+150)
        self.assertGreater(SOLE+394,152+200)
        # The endpoint is on the receiving side, above the catwalk.
        u,v,z=station(BAYS)
        self.assertAlmostEqual(u,x-108)
        self.assertAlmostEqual(v,y+54)
        self.assertEqual(z-SOLE,637)
        self.assertGreater(z-TRUSS_DEPTH,SOLE+571)

    def test_loader_landing_follows_skew(self):
        # Clipped to the envelope of the incoming tilted truss. Check
        # both rail and deck limits, including the bolt heads.
        for x in (-144,-142,-108,-100):
            mid = 54+(x+108)*DY/DX
            half = 48*RUN/DX
            self.assertGreater(mid-half,WEST_GAP[0]+2)
            self.assertLess(mid+half,WEST_GAP[1]-2)

    def test_skew_plate_matches_carrier(self):
        for x in (-143, -132):
            for u,z in ((-46,0),(-30,34.87),(0,46),(46,0)):
                p=inlet_point(x,u,z)
                self.assertTrue(8<p[1]<123 and 561<p[2]<688,p)
                s=((x+108)*RUN+u*DY)/DX
                q=station(BAYS,s,u,z)
                self.assertLess(math.dist(q,(p[0]+SHAFT[0],p[1]+SHAFT[1],p[2]+SOLE)),.001)

    def test_screen_house_acoustics(self):
        m=District()
        site.freight_air(m)
        targets={e["targetname"] for e in entities(m) if e["classname"]=="info_target"}
        scenes=[e for e in entities(m) if e["classname"]=="env_soundscape"]
        self.assertEqual({s["soundscape"] for s in scenes},{"c27.siding","c27.screen_house"})
        for s in scenes:
            self.assertEqual({s["position"+str(i)] for i in range(3)},targets)

    def test_belt_contacts(self):
        class Survey:
            def height(self,x,y):
                return 252
        m=District()
        site.unloader(m,Survey())
        props=[e for e in entities(m) if e.get("model")==path("quarry_span")]
        self.assertEqual(len(props),BAYS)
        for j,e in enumerate(props):
            start=tuple(map(float,e["origin"].split()))
            self.assertEqual(start,station(j))
            self.assertAlmostEqual(float(e["angles"].split()[1]),YAW,delta=.001)
            self.assertLess(math.dist(station(j,along=RUN),station(j+1)),.0001)
            self.assertEqual(int(e["solid"]),6)
        for j,height in SPANS:
            leg=next(e for e in entities(m) if e.get("model","").endswith(
                "quarry_bent_"+("low" if j==SPANS[0][0] else "high")+".mdl"))
            x,y,h=map(float,leg["origin"].split())
            self.assertAlmostEqual(h+height+TRUSS_DEPTH,station(j)[2])
            for side in (-1,1):
                a,b,z=seat(j,height,side)
                self.assertAlmostEqual(math.hypot(a-x,b-y),BAY_LEG)
                self.assertAlmostEqual(z,h)
            self.assertEqual(leg["solid"],"0")  # contact hull per post
        self.assertTrue(PROFILES["quarry_standard"][2])
        self.assertTrue(PROFILES["quarry_head"][2])
        self.assertAlmostEqual(RUN,math.hypot(DX,DY))
        self.assertGreater(RUN/RISE,5.)

    def test_civilian_exit_and_surface_logic(self):
        import headway as pen
        from foundry import COMPOUND_HULLS

        m = District()
        pen.attach(m)
        self.assertEqual(COMPOUND_HULLS["quarry_throat"], 4)
        things = list(entities(m))
        ramp, = [e for e in things if e.get("model") == path("quarry_throat")]
        self.assertEqual(int(ramp["solid"]), 6)
        self.assertEqual(tuple(map(float, ramp["origin"].split())), pen.GATE)
        field = [e for e in things if e.get("targetname") == pen.LOAD]
        self.assertEqual(sorted(int(s["solidity"]) for s in field), [0, 1, 1])
        self.assertTrue(all(s["classname"] == "func_brush" for s in field))
        vmf = "\n".join(m.entities)
        for item in ("hb_field,Disable", "hb_touch,Disable", "hb_grille,Kill",
                     "hb_contact,StopSound", "hb_hum,StopSound"):
            self.assertIn('"OnTrigger" "' + item + ',', vmf)
        for name in pen.VERMIN:
            sleeper, = [e for e in things if e.get("targetname") == name]
            self.assertEqual(sleeper["startburrowed"], "1")
            gate, = [e for e in things if e.get("targetname") == name + "_retreat"]
            self.assertEqual(gate["StartDisabled"], "1")
            for edge, dest in (("OnUnBurrowed", name + "_retreat,Enable"),
                               ("OnThumped", name + "_retreat,Trigger"),
                               ("OnTrigger", name + ",BurrowAway")):
                self.assertIn('"' + edge + '" "' + dest + ',', vmf)

    def test_booth_walk(self):
        m=District()
        site.booth(m)
        entities_=list(entities(m))
        self.assertEqual(len([e for e in entities_ if e["classname"]=="func_breakable"]),3)
        self.assertEqual(len([e for e in entities_ if e.get("model")==path("quarry_sash")]),3)
        ladder,=[e for e in entities_ if e["classname"]=="func_useableladder"]
        rungs=[e for e in entities_ if "metalladder002" in e.get("model","")]
        ends=[tuple(map(float,e["origin"].split())) for e in entities_
              if e["classname"]=="info_ladder_dismount"]
        self.assertEqual(len(ends),2)
        self.assertEqual(len(rungs),2)
        low,high=[tuple(map(float,ladder[k].split())) for k in ("point1","point0")]
        self.assertEqual(low,site.LADDER)
        self.assertEqual(high[:2],low[:2])
        self.assertGreater(high[2],site.DECK[2])
        self.assertLess(max(min(math.dist(pt,e) for e in ends) for pt in (low,high)),95)
        for e in rungs:
            x,y,z=map(float,e["origin"].split())
            self.assertAlmostEqual(x,low[0])
            self.assertGreaterEqual(y-low[1],25)
            self.assertEqual(e["solid"],"0")
        self.assertGreater(max(p[1] for p in ends)-site.DECK[1],20)
        package=set(files(used({"models":m.props})))
        for mat in ("sleeper","mill_red","zinc"):
            self.assertIn("materials/"+PREFIX+mat+".vmt",package)
        self.assertNotIn("materials/"+PREFIX+"roll_iron.vmt",package)
        self.assertIn("materials/"+PREFIX+"roll_iron.vmt",files(["quarry_span"]))
