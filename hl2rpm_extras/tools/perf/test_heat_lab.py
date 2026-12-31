"""Check spatial, occlusion and signal controls in the heatwave fixture."""
from pathlib import Path
import tempfile
import unittest

import numpy as np

import check_heat_lab as heat
import make_heat_lab


class JetTests(unittest.TestCase):
    def setUp(self):
        self.frames = {k: np.full((720, 1280), 45, np.uint8) for k in heat.STEPS}
        for pixels in self.frames.values():
            pixels[:, ::2] += 32
        for on in heat.PAIRS:
            for x in heat.COLUMNS.values():
                self.frames[on][264:302, x-25:x+25] += 6 if on == "mist" else 30

    def errors(self):
        return heat.check(heat.measure(self.frames))

    def test_clean(self):
        self.assertEqual(self.errors(), [])

    def test_missing(self):
        self.frames["night"] = self.frames["nightoff"].copy()
        self.assertIn("night missing heat_in", self.errors())

    def test_lifetime_extrapolation(self):
        self.frames["near"][205:310, 370:400] += 18
        self.assertIn("near oversized heat_out", self.errors())

    def test_occluded(self):
        self.frames["far"][310:410, 975:980] += 16
        self.assertIn("far foreground rail moved through steam_in", self.errors())

    def test_refraction_in_fog(self):
        self.frames["mist"] = self.frames["far"].copy()
        self.assertTrue(self.errors())

    def test_missing_bars(self):
        self.frames["dry"][:] = 66
        self.assertIn("near missing background bars", self.errors())

    def test_map(self):
        with tempfile.TemporaryDirectory() as directory:
            p = Path(directory) / "rpm_lab_heat.vmf"
            make_heat_lab.build().write(p)
            jets = [part for part in p.read_text(encoding="ascii").split("entity\n")
                    if '"classname" "env_steam"' in part]
        self.assertEqual(len(jets), 8)
        for kind in (0, 1):
            for bank, scale in (("near", 1), ("far", 4)):
                selected = [s for s in jets if f'"Type" "{kind}"' in s and f'"test_{bank}_' in s]
                self.assertEqual(len(selected), 2)
                for jet in selected:
                    self.assertIn(f'"JetLength" "{192*scale}"', jet)
                    self.assertIn(f'"Speed" "{64*scale}"', jet)
                    self.assertIn('"angles" "-90 0 0"', jet)
                for first, last in ((18, 48), (48, 14)):
                    self.assertTrue(any(f'"StartSize" "{first*scale}"' in j and
                                        f'"EndSize" "{last*scale}"' in j for j in selected))


if __name__ == "__main__":
    unittest.main()
