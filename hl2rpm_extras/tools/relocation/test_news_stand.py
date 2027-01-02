"""Footprints around the tram stop and the playable bookstall."""
import re
import unittest

import foundry
from architecture import District, axes
from forecourt import NEWS, STEP, WALK, island
from square import kiosk
from terez_bays import flagstones, walk


class EveningPost(unittest.TestCase):
    def test_silhouette_matches_at_the_station_door(self):
        for offset in (0, -1152-STEP):
            m = District()
            if offset:
                island(m,offset)
            else:
                kiosk(m)
            for part in ("news_roof", "news_name", "news_display"):
                model = foundry.path(part)
                piece, = [e for e in m.entities if model in e]
                self.assertIn(f'"origin" "{NEWS[0]} {NEWS[1]+offset} {WALK}"', piece)
                self.assertIn('"angles" "0 180 0"',piece)
                physical = part=="news_roof" and not offset
                self.assertIn(f'"solid" "{6 if physical else 0}"',piece)
            self.assertEqual(any('"targetname" "sq_news_door"' in e for e in m.entities),
                             not offset)
            self.assertEqual(any('"targetname" "sq_letter_boxes"' in e for e in m.entities),
                             not offset)

    def test_newsprint_and_fascia_are_not_global_overrides(self):
        for model,wrap in (("news_roof","press_cream"), ("news_display","press_page"),
                           ("news_name","press_red"), ("news_display","dispatch")):
            file = "materials/"+foundry.PREFIX+wrap+".vmt"
            self.assertIn(file,foundry.files([model]))
            self.assertNotIn(file,foundry.files(["teller"]))

    def test_letters_share_a_sheet_and_only_the_usable_kiosk_has_a_board(self):
        from postal_paper import STOCK
        for parts in (["news_board"],["news_display"],["news_board","news_display"]):
            for ext in ("vtf","vmt"):
                path = "materials/"+foundry.PREFIX+"press_notes."+ext
                self.assertEqual(list(foundry.files(parts)).count(path),1)
                self.assertNotIn(path,foundry.files(["news_roof"]))
        self.assertEqual(foundry.SURFACES["press_notes"][0],foundry.PREFIX+"press_notes")
        for name,(l,t,r,b) in STOCK.items():
            self.assertTrue(0<=l<r<=1024 and 0<=t<b<=1024)
            for other,(a,c,d,e) in STOCK.items():
                if name!=other:
                    self.assertTrue(r<=a or d<=l or b<=c or e<=t)
        for offset in (0,-1152-STEP):
            m = District()
            if offset:
                island(m,offset)
            else:
                kiosk(m)
            self.assertEqual(sum(foundry.path("news_board") in e for e in m.entities),
                             int(not offset))

    def test_jan_can_be_read_at_the_crease_but_not_from_the_adjacent_posters(self):
        from unittest.mock import Mock
        from cab_post import back, REPLY
        m=Mock()
        back(m,(0,0,0))
        (lo,hi,_),_=m.brush.call_args
        self.assertEqual(m.entity.call_args.kwargs["targetname"],REPLY)
        self.assertGreater(lo[0],-10.3)
        self.assertLess(hi[0],7.55)
        for x in (-9.85,3.74):
            for z in (48.2,73.6):
                self.assertTrue(lo[0]<=x<=hi[0] and lo[2]<=z<=hi[2],(lo,hi))
        self.assertLess(lo[1],-159)
        self.assertGreater(hi[1],-159)

    def test_lev_is_visible_above_the_counter(self):
        m = District()
        kiosk(m)
        x,y=NEWS
        for a,b,c,d,e,f in m._boxes:
            if d<=x-42 or a>=x+42 or e<=y-44 or b>=y+18:
                continue
            self.assertTrue(f<=WALK+43 or c>=WALK+97,(a,b,c,d,e,f))
        self.assertIn((x-58,y-20,WALK+39,x+58,y+15,WALK+43),m._boxes)

    def test_public_pavement_is_closed_under_both_surveys(self):
        for offset in (0,-1152-STEP):
            stones = list(flagstones(offset,distant=bool(offset)))
            west,east,south = (-2400,2400,-2272) if offset else (-768,676,-941)
            for i,(x0,x1,y0,y1,_) in enumerate(stones):
                self.assertTrue(west<=x0<x1<=east)
                self.assertTrue(south+offset<=y0<y1<=752+offset)
                for a,b,c,d,_ in stones[i+1:]:
                    self.assertTrue(x1<=a or b<=x0 or y1<=c or d<=y0)
            self.assertEqual(sum((x1-x0)*(y1-y0) for x0,x1,y0,y1,_ in stones),
                             (east-west)*(752-south))
            # Any part of the public street seen through the doors must
            # keep the same UV origin when the outdoor BSP is loaded.
            for a,b,c,d,t in flagstones(0):
                xx,yy=(a+b)/2,(c+d)/2+offset
                view, = [mat for l,r,n,s,mat in stones if l<xx<r and n<yy<s]
                self.assertEqual(t.name, view.name)
                self.assertEqual(t.u,view.u)
                self.assertEqual(t.v,view.v)
                self.assertAlmostEqual((view.sy-offset/view.v)%512,t.sy)
            self.assertEqual({axes(t,(0,0,1),())[0] for *_,t in stones},
                             {t.name for *_,t in stones})

    def test_overlays_land_only_on_their_local_section(self):
        m = District()
        walk(m,WALK,-48)
        faces = [re.search(r'"sides" "([^"]+)"',row)[1].split()
                 for row in m.entities if '"classname" "info_overlay"' in row]
        self.assertGreater(len(faces),4)
        self.assertTrue(all(0<len(face)<=4 for face in faces),faces)
        self.assertGreater(len(set(sum(faces,[]))),4)
