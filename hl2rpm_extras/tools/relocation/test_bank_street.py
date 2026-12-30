"""Street-level checks against actual generated entity and face records."""
from collections import Counter
import re
import unittest

from architecture import District
from doorways import atlas
from foundry import files, path, PREFIX
import landing
import nine
from test_baths import emitted_faces, pixel


def instances(scene,model):
    wanted='"model" "'+model+'"'
    for entity in scene.entities:
        if wanted in entity:
            yield tuple(map(float,re.search('"origin" "([^"]+)"',entity)[1].split()))


class StairFront(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.street=District()
        nine.landing_front(cls.street)

    def test_door_axis_and_walkable_kerbs(self):
        front=self.street
        for key in ("d_stairc","d_canteen"):
            link=atlas()["links"][key]
            x,y=link["anchors"]["nine"]
            # The landmark must still align to the moving part. The
            # return point is in the level field between sill and kerb.
            marker,=[t for t in front.entities if '"targetname" "'+link["landmark"]+'_entry"' in t]
            rx,ry,h=map(float,re.search('"origin" "([^"]+)"',marker)[1].split())
            self.assertEqual((rx,h),(x,nine.FOOTWAY))
            self.assertGreater(ry,y+32)
            self.assertTrue(any(a+16<x<c-16 and p+16<ry<q-16 and k==h
                                for a,p,b,c,q,k in front._boxes))
            for a,p,b,c,q,k in front._boxes:
                if a<x+16 and c>x-16 and p<-1130 and q>ry:
                    self.assertTrue(k<=h or b>h+72,(key,a,p,b,c,q,k))

    def test_matching_storefront(self):
        # Do not estimate another table placement in the exterior. The
        # two portals are on the same plane in the two coordinate sets.
        offsets=set()
        for door in ("d_stairc","d_canteen"):
            anchors=atlas()["links"][door]["anchors"]
            offsets.add(tuple(a-b for a,b in zip(anchors["nine"],anchors["landing"])))
        (dx,dy),=offsets
        inside=District()
        landing.canteen(inside)
        for model,n in (("models/props_wasteland/cafeteria_table001a.mdl",2),
                        ("models/props_wasteland/cafeteria_bench001a.mdl",4),
                        (path("wash_trays"),2)):
            actual=Counter(instances(self.street,model))
            placed=Counter((x+dx,y+dy,round(z+nine.FOOTWAY,4))
                           for x,y,z in instances(inside,model))
            self.assertEqual(actual,placed)
            self.assertEqual(sum(actual.values()),n)
        for e in self.street.entities:
            self.assertNotIn('"classname" "prop_loot_container"',e)
            self.assertNotIn('"classname" "npc_',e)

    def test_masonry_and_service_entries(self):
        block=District()
        nine.service_return(block,nine.Elevation(block,(-1390,-1402,nine.BANK),"east"))
        # Each 32 x 32 vent must meet the backing without falling
        # into the structure. Its two edges land under the common sill.
        covers=sorted(instances(block,"models/props_silo/wall_vent.mdl"))
        self.assertEqual(len(covers),2)
        for x,y,z in covers:
            self.assertTrue(any(b==x and p==y-16 and q==y+16 and k==z-16 and h==z+16
                                for a,p,k,b,q,h in block._boxes))
        # Only the pipe ends should enter the wall. Its display and
        # casing have to clear the brick return and the sill.
        (x,y,z),=instances(block,"models/props_c17/gasmeter003a.mdl")
        self.assertLessEqual(x-7.55,-1383)
        self.assertGreater(x-5.72,-1383)
        self.assertGreater(y-33.63,covers[-1][1]+28)
        self.assertGreater(z-43.31,nine.BANK+33)

    def test_jar_accepts_the_grip_relay(self):
        dock=District()
        nine.street(dock)
        jar,=[e for e in dock.entities if '"targetname" "n9_jar"' in e]
        self.assertIn('"classname" "prop_dynamic"',jar)
        self.assertIn('"StartDisabled" "1"',jar)
        grip,=[e for e in dock.entities if '"targetname" "n9_grip"' in e]
        self.assertLess(grip.index('SetParentAttachment'),grip.index('SetLocalOrigin'))
        self.assertLess(grip.index('SetLocalOrigin'),grip.index('n9_jar,Enable'))

    def test_fixed_car_supports(self):
        car=District()
        nine.stripped_estate(car)
        body,=instances(car,"models/props_vehicles/car002b.mdl")
        legs=list(instances(car,"models/props_junk/cinderblock01a.mdl"))
        self.assertEqual(len(legs),4)
        self.assertGreater(body[2]-21.32,nine.BANK+8)
        for x,y,z in legs:
            self.assertAlmostEqual(z-5,nine.BANK,delta=.2)
            self.assertAlmostEqual(body[2]-20.3,z+5,delta=.5)
        for e in car.entities:
            self.assertNotIn('"classname" "prop_physics"',e)

    def test_no_gaps_in_glazing(self):
        panes=[e for e in self.street.entities if '"classname" "func_brush"' in e
               and 'glass/glasswindowbreak070a' in e]
        self.assertEqual(len(panes),2)
        for e in panes:
            self.assertIn('"solidity" "2"',e)
            self.assertEqual(e.count('"material" "glass/glasswindowbreak070a"'),1)
        opaque=[points for points,face in emitted_faces(self.street,"glass/glasswindow026a")]
        self.assertEqual(len(opaque),3)
        extents=sorted((min(p[0] for p in points),max(p[0] for p in points))
                       for points in opaque)
        for (_,r),(l,_) in zip(extents,extents[1:]):
            self.assertEqual(l-r,3.5)
            self.assertTrue(any(a==r and b==l and p<=-1391<q and k-j==92
                                for a,p,j,b,q,k in self.street._boxes))

    def test_footway_identical_grid(self):
        faces=tuple(emitted_faces(self.street,"concrete/concretefloor015a"))
        flat=[face for points,face in faces if all(p[2]==nine.FOOTWAY for p in points)]
        self.assertGreaterEqual(len(flat),5)
        cuts=[face for points,face in faces if len({p[2] for p in points})>1]
        self.assertEqual(len(cuts),2)
        for axis in ("uaxis","vaxis"):
            for x,y in ((554,-1260),(-544,-1227),(208,-1227)):
                self.assertEqual(len({pixel(f,axis,(x,y,nine.FOOTWAY)) for f in flat+cuts}),1)

    def test_balcony_access_and_model_dependencies(self):
        decks=Counter(instances(self.street,path("bank_balcony")))
        self.assertGreater(len(decks),3)
        self.assertEqual(decks,Counter((x,y-1,z) for x,y,z in instances(self.street,path("bank_casement"))))
        for model,materials in (("bank_oriel",("pest_render","pest_glass","verdigris","joinery")),
                                ("bank_casement",("pest_glass","limewash","joinery")),
                                ("bank_marquee",("bath_glass","verdigris")),
                                ("bank_grille",("oxidised",)),("bank_shoe",("oxidised",)),
                                ("bank_lantern",("pest_render","pest_glass","verdigris"))):
            packed=set(files([model]))
            self.assertIn(path(model),packed)
            for name in materials:
                self.assertIn("materials/"+PREFIX+name+".vmt",packed)


if __name__=="__main__":
    unittest.main()
