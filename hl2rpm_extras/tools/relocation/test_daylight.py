"""Continuity across West Station and the square, down to the hardware."""
import re
import unittest

from architecture import District
from facades import Elevation
import daylight
from forecourt import PLOTS, STEP, WALK, background
from foundry import files, path, PREFIX


def placed(scene,name):
    for row in scene.entities:
        if '"model" "'+name+'"' in row:
            yield tuple(map(float,re.search('"origin" "([^"]+)"',row)[1].split()))


class Daylight(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.scene=District()
        cls.front=Elevation(cls.scene,(*daylight.LOT,WALK),"north")
        daylight.house(cls.front)

    def test_one_plot_with_a_clear_pavement(self):
        x,y=daylight.LOT
        lot,=[a for a in PLOTS if a[0]==daylight.LOT]
        self.assertEqual(lot[1],"north")
        self.assertEqual((lot[3]*lot[6],lot[7]),(daylight.WIDTH,daylight.DEPTH))
        # Neither a sill nor the bracket may intersect a standing hull
        # on the direct walk behind the tram poles.
        for a,b,h,c,d,k in self.scene._boxes:
            if h<WALK+76 and k>WALK:
                self.assertLessEqual(d,y+22)
            self.assertTrue(x-daylight.WIDTH<=a<c<=x)
        self.assertIn(daylight.PHOTO,self.scene.materials)
        canopy,=placed(self.scene,"models/props_c17/awning001a.mdl")
        self.assertGreater(canopy[2]-22, WALK+94)

    def test_two_client_frames_on_either_side_of_the_missing_print(self):
        photos=list(placed(self.scene,"models/props_c17/frame002a.mdl"))
        self.assertEqual(len(photos),2)
        case,=placed(self.scene,path("studio_case"))
        self.assertGreater(photos[0][0]-case[0],38)
        self.assertGreater(case[0]-photos[1][0],38)
        for x,y,z in photos:
            self.assertLessEqual(abs(y-case[1]-10.7),.05)
            self.assertGreater(z-17.1, case[2]+16.5)
            self.assertLess(z+17.1, case[2]+58.)
        # The old portrait skins are mounted from HL2, never repackaged.
        self.assertEqual(len([s for s in self.scene.entities if 'frame002a.mdl' in s and
                              'prop_dynamic_override' in s and ('"skin" "2"' in s or '"skin" "3"' in s)]),2)

    def test_same_silhouette_across_the_hall_transition(self):
        offset=-1152-STEP
        far=District()
        background(far,offset)
        for item in ("studio_roof","studio_attic","studio_wings","studio_sashes"):
            a,=placed(self.scene,path(item))
            b,=placed(far,path(item))
            self.assertEqual(b,(a[0],a[1]+offset,a[2]))
        self.assertFalse(list(placed(far,path("studio_case"))))
        self.assertFalse(list(placed(far,path("studio_door"))))

    def test_light_samples_clear_the_masonry_and_the_sill(self):
        rows=self.scene.entities
        for key in ("case","door","sashes","wings","attic","roof"):
            target="plate_"+key
            part,=[row for row in rows if path("studio_"+key) in row]
            self.assertIn('"lightingorigin" "'+target+'"',part)
            lamp,=[row for row in rows if '"targetname" "'+target+'"' in row]
            self.assertIn('"info_lighting"',lamp)
            x,y,z=map(float,re.search('"origin" "([^"]+)"',lamp)[1].split())
            self.assertGreater(y,daylight.LOT[1]+30)
            for a,b,h,c,d,k in self.scene._boxes:
                self.assertFalse(a<=x<=c and b<=y<=d and h<=z<=k,key)

    def test_glass_and_sash_materials_pack_with_their_owner(self):
        for key,names in {
            "studio_sashes":"linden north_light verdigris ticking",
            "studio_wings":"verdigris rose_plaster limewash joinery pest_glass",
            "studio_roof":"bath_glass verdigris limewash joinery pest_glass",
            "studio_door":"pest_glass",
            "studio_case":"linden newsprint",
            "studio_attic":"joinery limewash pest_glass"}.items():
            owned=list(files([key]))
            self.assertIn(path(key),owned)
            for name in names.split():
                self.assertIn("materials/"+PREFIX+name+".vmt",owned)


if __name__=="__main__":
    unittest.main()
