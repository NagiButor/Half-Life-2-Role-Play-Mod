"""Check the bath house as built, including the sidewalk texture rotation."""
import math
import re
import unittest

from architecture import District
from foundry import PREFIX, files, path
import nine


def emitted_faces(m, material):
    for entity in m.entities:
        for side in entity.split("\n\t\tside\n")[1:]:
            p = dict(re.findall(r'^\s*"([^"]+)" "([^"]+)"',side.split("}")[0],re.M))
            if p.get("material") == material:
                xyz = [tuple(map(float,t.split())) for t in re.findall(r"\((.*?)\)",p["plane"])]
                yield xyz,p


def pixel(face, axis, point):
    u,v,w,shift,k = map(float,face[axis].replace("[","").replace("]","").split())
    return (sum(a*b for a,b in zip(point,(u,v,w)))/k + shift) % 512


class BathHouse(unittest.TestCase):
    def test_quadrant_meets_both_straights(self):
        m = District()
        nine.bath_pavement(m)
        height = nine.BANK+5.75
        def top(letter):
            return [face for points,face in emitted_faces(m,"concrete/concretefloor028"+letter)
                    if all(p[2]==height for p in points)]
        west,east = top("c")
        arc, = top("d")
        for step in (0, 9.5, 64, 115.75, 128):
            a,b = (-320,1232-step,height),(-320+step,1232,height)
            self.assertEqual(pixel(west,"uaxis",a),pixel(arc,"uaxis",a))
            self.assertEqual(pixel(west,"vaxis",a),pixel(arc,"vaxis",a))
            self.assertEqual(pixel(east,"uaxis",b),-pixel(arc,"vaxis",b) % 512)
            self.assertEqual(pixel(east,"vaxis",b),pixel(arc,"uaxis",b))
            self.assertEqual(pixel(arc,"uaxis",a),4*step % 512)
            self.assertEqual(pixel(east,"uaxis",b),4*step % 512)

    def test_courses_end_at_the_mouldings(self):
        m = District()
        nine.baths(m)
        courses = []
        for points,face in emitted_faces(m,"plaster/plasterwall036a"):
            if all(p[1]==1294.5 for p in points):
                lo,hi = min(p[2] for p in points),max(p[2] for p in points)
                courses.append((lo-nine.BANK,hi-nine.BANK))
                # Keep the dark band at the head of the stock sheet out of view.
                self.assertLess(abs(pixel(face,"vaxis",(0,0,hi))-149),1)
                self.assertLess(abs(pixel(face,"vaxis",(0,0,lo))-495),1)
        self.assertEqual(sorted(courses),[(0,141),(147,206),(212,374)])

    def test_screen_collision_is_absent_at_the_door(self):
        m = District()
        nine.baths(m)
        def positions(model):
            return [tuple(map(float,re.search('"origin" "([^"]+)"',e)[1].split()))
                    for e in m.entities if '"model" "'+path(model)+'"' in e]
        windows = positions("quay_screen")
        door, = positions("quay_type")
        self.assertEqual(len(windows),4)
        self.assertEqual(len(positions("quay_brow")),5)
        self.assertLess(door[1],1299-81)  # sign in front of the drip edge
        for x,y,z in windows:
            self.assertGreater(abs(x-door[0]),140)
            self.assertIn((x-54,1299-18.4,z+23.1,x+54,1299-5,z+141),m._boxes)
        screens = [(x,a) for x,y,z,a,b,c in m._boxes if math.isclose(y,1299-18.4)]
        self.assertEqual(len(screens),len(windows))
        self.assertTrue(all(b < door[0]-77 or a > door[0]+77 for a,b in screens))

    def test_materials_follow_their_models(self):
        for name,mats in (("quay_brow",("limewash","bath_glass","rose_plaster","joinery")),
                          ("quay_screen",("bath_glass","limewash","joinery")),
                          ("quay_type",("limewash","enamel")),
                          ("quay_order",("mandate","oxidised"))):
            manifest = set(files([name]))
            for mat in mats:
                self.assertIn("materials/"+PREFIX+mat+".vmt",manifest)
            self.assertNotIn(PREFIX+name+".phy",manifest)
            self.assertIn(path(name),manifest)
        self.assertNotIn("materials/"+PREFIX+"mandate.vmt",files(["quay_screen"]))


if __name__=="__main__":
    unittest.main()
