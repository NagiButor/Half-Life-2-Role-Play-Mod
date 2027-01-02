"""Shared edges at the tram viaduct. A tyre must see one height."""
from itertools import combinations
import re
import unittest

from architecture import District
from square import (DECK, DRAINS, EAST, JOINTS, PARAPET, SUPPORTS,
                    VIADUCT_STAIRS, WEST, roadbed)


class BearingSeat(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        m=District()
        roadbed(m)
        cls.rectangles=sorted(m._boxes)
        cls.deck="\n".join(m.entities)

    def test_every_point_has_one_wearing_surface(self):
        total=0
        for a,b,h,c,d,k in self.rectangles:
            self.assertEqual((h,k),(DECK-3,DECK))
            self.assertTrue(WEST<=a<c<=EAST and 117<=b<d<=436)
            total+=(c-a)*(d-b)
        self.assertEqual(total,(EAST-WEST)*(436-117))
        for left,right in combinations(self.rectangles,2):
            a,b,_,c,d,_=left
            u,v,_,w,z,_=right
            self.assertFalse(a<w and u<c and b<z and v<d,(left,right))

    def test_edges_use_one_texture_grid_through_joints_and_paint(self):
        axis=re.findall(r'"material" "concrete/concretefloor033([abc])"\s+'
                        r'"uaxis" "([^"]+)"\s+"vaxis" "([^"]+)"',self.deck)
        self.assertEqual(set(a for a,_,_ in axis),set("abc"))
        self.assertEqual(len(set(v for _,_,v in axis)),1)
        self.assertEqual(len(set((a,u) for a,u,_ in axis)),3)
        params={a:tuple(map(float,u.removeprefix("[0 -1 0 ").split("] "))) for a,u,_ in axis}

        def texel(a,y,width):
            shift,scale=params[a]
            return (shift-y/scale)%width

        # Sample the written Hammer axes, including VMF rounding.
        for y in (206,346):
            s=texel("a",y,512)
            self.assertLess(min(s,512-s),.04)
        for y,name,u in ((206,"b",4),(135,"b",252),(346,"c",252),(417,"c",4)):
            self.assertAlmostEqual(texel(name,y,256),u,delta=.04)
        self.assertIn("concrete/concretefloor033y",self.deck)

    def test_drains_clear_stairs_posts_and_bearings(self):
        for lo,hi in JOINTS:
            self.assertIn((lo+hi)/2,SUPPORTS)
        for a,c in DRAINS:
            for x in (*PARAPET,*VIADUCT_STAIRS):
                self.assertFalse(a<=x<=c)
            for lo,hi in JOINTS:
                self.assertTrue(c<=lo or a>=hi)
            for y in (136,405):
                self.assertIn((a,y,DECK-3,c,y+11,DECK),self.rectangles)
        self.assertEqual(self.deck.count('"material" "metal/metalgrate017a"'),2*len(DRAINS))


if __name__=="__main__":
    unittest.main()
