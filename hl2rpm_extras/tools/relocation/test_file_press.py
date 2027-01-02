"""Contact, travel, and assembly checks for the counter at West Station."""
import math
import unittest

import file_press as press


class FilePressTests(unittest.TestCase):
    def test_contact_only_on_a_stationary_card(self):
        self.assertEqual(press.pose(0), press.pose(press.FRAMES))
        self.assertEqual(press.pose(0), press.pose(1))
        imprint = []
        previous = 0.
        for f in range(press.FRAMES + 1):
            (_, (paper, _), (punch, _), (axle, angle)) = press.pose(f)
            self.assertEqual(axle, press.bed(*press.AXLE))
            distance = math.dist(press.bed(0, 0, .11), paper)
            self.assertAlmostEqual(distance, angle*press.RADIUS)
            self.assertLess(abs(angle-previous), math.pi, "ambiguous shortest arc")
            previous = angle
            if punch != press.BONES[2][2]:
                self.assertAlmostEqual(distance, press.FEED)
            if punch == press.bed(3, 7.86, 0.):
                imprint.append(f)
        self.assertEqual(imprint, [press.CONTACT, press.CONTACT+1, press.CONTACT+2])

    def test_sequence_selects_the_carbon_at_contact(self):
        qc = press.studio_text()
        self.assertEqual(qc.count("event 1100"), 2)
        self.assertEqual(qc.count("event 1004"), 4)
        self.assertEqual(qc.count("$lod "), 2)
        self.assertNotIn("loop", qc)
        self.assertIn("    blank\n"+"".join(f'    studio "{card}.smd"\n' for card in press.CARDS), qc)
        for i, name in enumerate(("issued", "amended"), 1):
            seq = qc.split(f'$sequence "{name}"')[1].split('$')[0]
            self.assertIn(f'event 1100 {press.CONTACT} "FireUser{i}"', seq)
            self.assertIn(f'event 1004 {press.CONTACT} "DoorHandles.Locked1"', seq)
        smd = press.skeleton(range(press.FRAMES + 1))
        self.assertEqual(smd.count("time "), press.FRAMES+1)

    def test_bsp_inventory_and_material_atlas(self):
        self.assertEqual(len(press.FILES), len(set(press.FILES)))
        for card in press.CARDS:
            for ext in (".vmt", ".vtf"):
                self.assertIn("materials/models/city27/"+card+ext, press.FILES)
        for ext in press.PARTS:
            self.assertIn(press.MODEL+ext, press.FILES)
        self.assertEqual(press.PATCH.keys(), press.COLOUR.keys())
        for key in (*press.CARDS, *press.PATCH):
            for v, hi in zip(press.uv(key, 0, 0), press.uv(key, 1, 1), strict=True):
                self.assertTrue(0 < v < hi < 1)
