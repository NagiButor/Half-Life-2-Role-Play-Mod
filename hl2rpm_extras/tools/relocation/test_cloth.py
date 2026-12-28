"""Model and archive checks for the two authored cloth props."""
from pathlib import Path
import tempfile
import unittest

import numpy as np

import cloth
import rail_sock
import washline


class Cloth(unittest.TestCase):
    def test_compiler_inputs(self):
        with tempfile.TemporaryDirectory() as tmp:
            for prop in (rail_sock, washline):
                model, mat = prop.MODEL, prop.FABRIC
                geom = prop.mesh()
                name = Path(model).name
                qc = cloth.cut(Path(tmp) / name, model, mat, geom)
                self.assertIn('"'+model[7:]+'.mdl"', qc.read_text())
                self.assertIn('"'+name+'.smd"', qc.read_text())
                smd = qc.with_suffix(".smd").read_text()
                self.assertEqual(smd.count("\n"+Path(mat).name+"\n"), len(geom[3]))
                self.assertIn(model+".dx90.vtx", prop.FILES)
                self.assertIn(mat+".vmt", prop.FILES)
                self.assertIn(mat+".vtf", prop.FILES)

    def test_line_span_and_clearance(self):
        p, normals, uv, tri = washline.mesh()
        self.assertTrue(np.all(np.isfinite(p)))
        self.assertTrue(np.allclose(np.linalg.norm(normals, axis=1), 1))
        self.assertEqual((p[:, 0].min(), p[:, 0].max()), (0, washline.SPAN))
        self.assertTrue((uv >= 0).all() and (uv <= 1).all())
        self.assertLess(len(tri), 2000)
        # Lowest hem remains above a standing player on the court floor.
        self.assertGreater(p[:, 2].min()+288, 86)
        self.assertEqual(washline.weave().shape, (256, 512, 4))
