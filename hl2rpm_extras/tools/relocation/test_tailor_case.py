"""Tests for the portable sewing case and the visible ticket in the Square."""
from math import cos, sin, radians
from pathlib import Path
import tempfile
import unittest

import story
from dlgedit import world_export
import tailor_case as box


class WestParcels(unittest.TestCase):
    def test_case_is_the_same_world_reference(self):
        with tempfile.TemporaryDirectory() as tmp:
            p = story.make_project(Path(tmp))
            layer = p.maps[story.SQUARE]
            ref, = [r for r in layer.refs if r.name == "sq_alterations"]
            self.assertEqual((ref.id,ref.type,ref.add_to_saves),(61,"container",True))
            self.assertEqual(ref.model,box.ROOT+".mdl")
            self.assertEqual(ref.keyvalues["loot_previous_model"],box.PREVIOUS)
            block = world_export.layer_kv(p,layer).block("refs").block("61")
            self.assertEqual(block.block("keyvalues").get("loot_previous_model"),box.PREVIOUS)
            self.assertEqual(block.get("loot_items"),"bobby_pin:2;"+box.ITEM)
            self.assertEqual(box.ITEM,story.COUNTERFOIL)
            self.assertIn(ref.model,box.FILES)

    def test_handles_unfasten_before_lift(self):
        self.assertEqual(box.pose(0),(0,0,0,0))
        for f in range(box.FRAMES+1):
            base,lid,a,b = box.pose(f)
            self.assertEqual(base,0)
            if lid<0:
                self.assertEqual((a,b),(-radians(87),-radians(87)))
            self.assertEqual(box.pose(f),box.pose(box.FRAMES-f,True))
        self.assertAlmostEqual(box.pose(box.FRAMES)[1],-radians(103))
        self.assertNotEqual(box.pose(2)[2],box.pose(2)[3])
        self.assertEqual(box.skeleton([0]),box.skeleton([box.FRAMES],True))
        self.assertEqual(box.skeleton([0],True),box.skeleton([box.FRAMES]))

    def test_front_lip_and_hinges_clear_the_rim(self):
        # Sweep both edges of the welt and the padded board through the
        # opening motion. A point below the rim must sit behind the shell.
        for f in range(4*box.FRAMES+1):
            a = box.pose(f/4)[1]
            for y in (-box.DEPTH-.09,box.DEPTH+.09):
                for z in (box.SEAM+.019,7.12):
                    dy,dz = y-box.HINGE,z-box.SEAM
                    h = box.SEAM+dy*sin(a)+dz*cos(a)
                    depth = box.HINGE+dy*cos(a)-dz*sin(a)
                    self.assertTrue(h>box.SEAM or depth>box.DEPTH+.09)
        self.assertAlmostEqual(-33.4+box.Z0,-42.)

    def test_lid_and_clasp_cues_stay_together(self):
        qc = box.studio_text()
        for name,command in (("loot_open","DoorHandles.Unlocked3"),
                             ("loot_close","DoorHandles.Locked1")):
            seq = qc.split('$sequence "'+name+'"',1)[1].split('\n}',1)[0]
            self.assertEqual(seq.count("event 1004"),1)
            self.assertIn(command,seq)
        self.assertIn('$bodygroup "supply_'+story.COUNTERFOIL+'"',qc)
        self.assertIn('$collisionmodel "base.smd"',qc)
        self.assertEqual(qc.count("$lod "),2)
        self.assertNotIn("$staticprop",qc)
        self.assertEqual(len(box.FILES),len(set(box.FILES)))

    def test_all_patterns_land_inside_the_texture(self):
        self.assertEqual(set(box.PALETTE),set(box.PATCHES))
        for key in box.PALETTE:
            lo,hi = box.uv(key,0,0), box.uv(key,1,1)
            for a,b in zip(lo,hi):
                self.assertTrue(0<a<b<1)
