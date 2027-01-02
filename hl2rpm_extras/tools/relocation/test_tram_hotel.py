"""Checks at the corner of the machinist's yard and the old hotel."""
from math import cos, hypot, radians, sin
import re
import unittest

from architecture import District
from facades import Elevation
from forecourt import PLOTS, STEP, WALK, background
from foundry import PREFIX, files, path
import tram_hotel as hotel


def mounts(m, model):
    for row in m.entities:
        data=dict(re.findall(r'"([^"]+)" "([^"]*)"',row))
        if data.get("model")==model:
            yield (*map(float,data["origin"].split()),float(data["angles"].split()[1]))


class Hotel(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.scene=District()
        hotel.hotel(Elevation(cls.scene,(*hotel.LOT,WALK),"east"))

    def test_lot_and_crown_terminate_at_the_masonry(self):
        plot,=[a for a in PLOTS if a[0]==hotel.LOT]
        self.assertEqual((plot[1],plot[3]*plot[6],plot[7]),("east",hotel.WIDTH,hotel.DEPTH))
        for sign in (-1,1):
            u,v=hotel.point(sign*hotel.SWEEP)
            self.assertAlmostEqual(u,sign*hotel.HALF)
            self.assertAlmostEqual(v,6)
        self.assertLess(hotel.CENTRE+hotel.HALF,hotel.DIVIDE)
        self.assertEqual(hotel.point(0),(0,hotel.FRONT))

    def test_sashes_are_tangent_and_look_outwards(self):
        # Radius is perpendicular to the chord of each room.
        x,y=hotel.LOT
        cx,cy=x+hotel.FRONT-hotel.R,y+hotel.CENTRE
        lights=list(mounts(self.scene,path("hotel_lights")))
        self.assertEqual(len(lights),5)
        for a,b,z,yaw in lights:
            self.assertEqual(z,WALK+hotel.BASE)
            self.assertAlmostEqual(hypot(a-cx,b-cy),hotel.R,delta=.001)
            theta=radians(yaw-90)
            self.assertAlmostEqual((a-cx)*cos(theta)+(b-cy)*sin(theta),hotel.R,delta=.001)
            self.assertAlmostEqual((a-cx)*sin(theta)-(b-cy)*cos(theta),0,delta=.002)
        for (a,b,*_),(c,d,*_) in zip(lights,lights[1:]):
            self.assertGreater(hypot(c-a,d-b),99)

    def test_sight_lines_match_the_concourse(self):
        offset=-1152-STEP
        far=District()
        background(far,offset)
        for k in ("bow","lights","vane","service","shutters"):
            model=path("hotel_"+k)
            a=list(mounts(self.scene,model))
            b=list(mounts(far,model))
            self.assertEqual(len(a),{"lights":5,"service":9}.get(k,1))
            self.assertEqual(len(a),len(b))
            for (x,y,z,r),(u,v,w,s) in zip(a,b):
                self.assertAlmostEqual(y+offset,v,places=3)
                self.assertEqual((x,z,r),(u,w,s))
        self.assertIn(hotel.SIGN,self.scene.materials)
        self.assertIn(hotel.SIGN,far.materials)

    def test_no_low_obstacle_or_overlap_with_the_workshop(self):
        x,y=hotel.LOT
        for x0,y0,z0,x1,y1,z1 in self.scene._boxes:
            if z0<WALK+76 and z1>WALK:
                self.assertLessEqual(x1,x+22)
            if x1>x and z0<232 and z1>WALK:
                self.assertLessEqual(y1,-305)
        for r in self.scene.entities:
            if '"classname" "info_lighting"' not in r:
                continue
            a,b,h=map(float,re.search('"origin" "([^"]+)"',r)[1].split())
            self.assertFalse(any(l<=a<=u and v<=b<=w and i<=h<=j
                                 for l,v,i,u,w,j in self.scene._boxes))

    def test_lock_is_seated_at_the_meeting_stiles(self):
        clamp,=mounts(self.scene,"models/props_combine/combine_lock01.mdl")
        x,y=hotel.LOT
        self.assertEqual(clamp,(x+7,y+hotel.CENTRE,WALK+57,270))
        lock,=[p for p in self.scene.entities if "combine_lock01.mdl" in p]
        self.assertIn('"lightingorigin" "hotel_lock"',lock)
        self.assertIn((x,y+352,WALK+5,x+5,y+416,WALK+113),self.scene._boxes)

    def test_model_owns_dependency_and_lod_materials(self):
        for k,dependencies in {
            "bow":"pest_render limewash cutstone socle",
            "lights":"pest_glass limewash joinery cutstone",
            "service":"pest_glass limewash joinery cutstone",
            "shutters":"joinery",
            "vane":"socle zinc"}.items():
            model="hotel_"+k
            included=set(files([model]))
            self.assertIn(path(model),included)
            for mat in dependencies.split():
                self.assertIn("materials/"+PREFIX+mat+".vmt",included)


if __name__=="__main__":
    unittest.main()
