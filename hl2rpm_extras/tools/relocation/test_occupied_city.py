"""Keep the campaign's rules independent of optional editor templates."""
from pathlib import Path
import tempfile
import unittest

import numpy as np

import cast
import story


class OccupiedCity(unittest.TestCase):
    def setUp(self):
        folder = tempfile.TemporaryDirectory()
        self.addCleanup(folder.cleanup)
        self.project = story.make_project(Path(folder.name))
        self.actors = {n.targetname: n.actor for n in self.project.npcs}

    def test_jobs_do_not_confer_immunity(self):
        self.assertTrue(self.actors)
        self.assertEqual([who for who, a in self.actors.items() if a.essential], [])

    def test_spore_suits_stop_at_the_cordon(self):
        # Check placements, not just a person's first appearance. Someone
        # crossing districts has to take off the suit after leaving the cordon.
        for cell, layer in self.project.maps.items():
            if cell != "c27_quarantine":
                for ref in layer.refs:
                    if ref.npc:
                        self.assertNotIn("hazmat", self.actors[ref.npc].model.lower(),
                                         (cell, ref.npc))

    def test_voice_follows_the_face_covering(self):
        self.assertTrue(self.actors[story.DENI].model.startswith("models/humans/"))
        self.assertEqual(self.actors[story.SAVA].model, "models/puntleycmb/workernpc.mdl")
        signal = np.random.default_rng(74).normal(size=6400)
        normal = cast.mix(signal, "mira", {})
        np.testing.assert_array_equal(cast.mix(signal, "deni", {}), normal)
        self.assertFalse(np.allclose(cast.mix(signal, "sava", {}), normal))


if __name__ == "__main__":
    unittest.main()
