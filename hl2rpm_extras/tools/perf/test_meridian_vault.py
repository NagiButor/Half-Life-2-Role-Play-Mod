"""The game capture must show both a distant cue and a dark ceiling."""
import unittest

import numpy as np

import meridian_vault as vault


class Vault(unittest.TestCase):
    @staticmethod
    def frame(i):
        frame = np.zeros((1080,1920),dtype=np.uint8)
        frame[472:625,773:960] = {23:20,24:140,25:95,26:49,27:3,28:1,29:14}.get(i+12,120)
        return frame

    def test_separate_opening_and_roof(self):
        values = vault.measure(self.frame)
        self.assertFalse(vault.check(values))
        for change in ({"ceiling":28},{"entrance":[121,48,20]},{"night":[120,70]},
                       {"disabled":115},{"fog":0},{"native":73},{"entrance":[157]*11}):
            with self.subTest(change):
                self.assertTrue(vault.check({**values,**change}))

    def test_missing_camera_sample(self):
        header="temporal input 1440x810 history 1920x1080\n"
        poses=[f"setpos 1306.000000 {y}.000000 1418.000000;setang -6.998291 80.996704 0.000000\n"
               for y in range(2090,2291,20)]
        vault.path_check(header+"".join(poses))
        for seq in (poses[:-1],poses[::-1],poses+poses):
            with self.assertRaises(ValueError):
                vault.path_check(header+"".join(seq))
