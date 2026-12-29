"""Real prop on the card and the floor with one small convex pickup body."""
import tempfile
import unittest
from pathlib import Path

import numpy as np

import cloth
import mess_tin
from story import SOUP, make_project


class MessTin(unittest.TestCase):
    def test_shape(self):
        p, n, uv, tris = mess_tin.mesh()
        a, b, c = p[tris].transpose(1, 0, 2)
        face = np.cross(b-a, c-a)
        self.assertLess(len(tris), 1800)
        self.assertTrue(np.all(np.isfinite(p)))
        self.assertTrue(np.all((uv >= 0) & (uv <= 1)))
        self.assertTrue(np.allclose(np.linalg.norm(n, axis=1), 1))
        self.assertTrue(np.all((face * n[tris].mean(axis=1)).sum(axis=1) > 1e-6))
        # Keep the food above the foot and inside the folded lip.
        top = len(mess_tin.PROFILE) * 41 + 84
        self.assertLess(np.max(np.linalg.norm(p[top:, :2], axis=1)), mess_tin.PROFILE[-1][0])
        self.assertLess(p[top:, 2].max(), p[:, 2].max())
        self.assertLess(np.ptp(p[:, 2]), np.ptp(p[:, 0]) * .6)

    def test_pickup_body(self):
        p, _, _, tris = mess_tin.hull()
        self.assertLessEqual(len(p), 24)
        self.assertEqual(len(tris), 2*len(p)-4)
        self.assertAlmostEqual(p[:, 2].min(), min(z for r, z, v in mess_tin.PROFILE))
        a, b, c = p[tris].transpose(1, 0, 2)
        plane = np.cross(b-a, c-a)
        self.assertTrue(np.all(np.sum(plane*a, axis=1) > 0))
        for face, pt in zip(plane, a):
            self.assertLess(np.max((p-pt) @ face), 1e-8)

    def test_pickup_winding(self):
        with tempfile.TemporaryDirectory() as tmp:
            qc = cloth.cut(Path(tmp), mess_tin.MODEL, mess_tin.ENAMEL, mess_tin.mesh())
            rows = qc.with_suffix(".smd").read_text().split("triangles\n")[1].splitlines()
            vertices = [list(map(float, row.split()[1:7])) for row in rows if row.startswith("0 ")]
            tri = np.array(vertices).reshape(-1, 3, 6)
        a, b, c = tri[:, :, :3].transpose(1, 0, 2)
        face = np.cross(b-a, c-a)
        self.assertTrue(np.all(np.sum(face * tri[:, :, 3:].mean(axis=1), axis=1) > 0))

    def test_kit_and_collision(self):
        item = next(i for i in make_project(Path("hl2rpm")).items if i.id == SOUP)
        self.assertEqual(item.model, mess_tin.MODEL+".mdl")
        self.assertIn(mess_tin.MODEL+".phy", mess_tin.FILES)
        self.assertGreater(item.heal, 0)
        self.assertEqual(mess_tin.enamel().shape, (512, 512, 4))
        with tempfile.TemporaryDirectory() as tmp:
            qc = cloth.cut(Path(tmp), mess_tin.MODEL, mess_tin.ENAMEL, mess_tin.mesh(),
                           surface="metal", mass=item.weight, hull=mess_tin.hull()).read_text()
        self.assertIn('$collisionmodel "mess_tin_hull.smd"', qc)
        self.assertIn('$surfaceprop "metal"', qc)
        self.assertIn('$mass 0.5', qc)
