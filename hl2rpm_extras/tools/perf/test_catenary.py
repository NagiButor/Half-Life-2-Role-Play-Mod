"""Safeguards for the outer-scene cable tours."""
import json
from pathlib import Path
import re
import tempfile
import unittest

import numpy as np
from PIL import Image

import check_catenary as cables


class CatenaryTests(unittest.TestCase):
    def test_contrast_is_signed(self):
        dark = np.full((21, 260), 13, np.uint8)
        sky = np.full_like(dark, 228)
        self.assertEqual(cables.compare(dark, sky),
                         {"visible": dark.size, "bright": 0, "peak": 215})
        self.assertEqual(cables.compare(sky, dark),
                         {"visible": 0, "bright": dark.size, "peak": -215})
        with self.assertRaises(ValueError):
            cables.compare(dark, sky[:10])

    def test_distinguish_hidden_dark_and_glowing(self):
        for name in cables.CASES:
            sky = cables.region(name, np.full((1080, 1920), 128, np.uint8))
            for offset, good in [(0, False), (-20, True), (-185, False), (90, False)]:
                with self.subTest(name=name, offset=offset):
                    line = sky.astype(np.int16)
                    line.flat[:1800] += offset
                    line = np.clip(line, 0, 255).astype(np.uint8)
                    errors = cables.check(name, {"mist": cables.compare(line, sky)})
                    self.assertEqual(not errors, good)
            with self.assertRaises(ValueError):
                cables.region(name, np.zeros((720, 1280)))

    def test_chain_mask_on_gradient(self):
        base = np.linspace(35, 177, 1280)
        for period in (0, 6, 11, 22):
            with self.subTest(period=period):
                image = np.tile(base, (720, 1))
                if period:
                    image[342:381, np.arange(1280) % period < period // 2] -= 32
                measures = cables.links(image)
                self.assertEqual(not cables.check("rpm_lab_cable", measures), period == 11)
                image[:, 704:] = 95
                self.assertTrue(cables.check("rpm_lab_cable", cables.links(image)))
        with self.assertRaises(ValueError):
            cables.links(image[:, 128:])

    def test_read_real_tour_and_check_order(self):
        with tempfile.TemporaryDirectory() as d:
            root = Path(d)
            tour = Path(cables.__file__).with_name("meridian_wires.txt")
            labels = re.findall(r"\becho BENCH_(\w+)", tour.read_text(encoding="utf-8"))
            report = dict(map="c27_square", fov_desired=90, mode="960m",
                          backbuffer=[1920, 1080], frame=[1440, 810],
                          steps=[{"label": key} for key in labels],
                          images=[key + ".png" for key in labels])
            for name in labels:
                img = Image.new("L", (1920, 1080), 162)
                if name in ("bridge", "mist"):
                    img.paste(142, (100, 215, 700, 218))
                img.save(root / (name + ".png"))

            def read(**kw):
                (root / "summary.json").write_text(json.dumps({**report, **kw}), encoding="utf8")
                return cables.read(root)

            level, observed = read()
            self.assertEqual(observed["bridge"]["visible"], 1800)
            self.assertEqual(observed["mist"]["peak"], 20)
            self.assertEqual(cables.check(level, observed), [])
            for change in ({"mode": "forward"}, {"fov_desired": 76}, {"map": "d2_coast_05"},
                           {"frame": [1920, 1080]}, {"images": ["mist.png"] * len(labels)},
                           {"steps": list(reversed(report["steps"]))}):
                with self.assertRaises(ValueError):
                    read(**change)


if __name__ == "__main__":
    unittest.main()
