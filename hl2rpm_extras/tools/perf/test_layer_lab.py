"""Acceptance checks for the smoke, sprite and beam capture reader."""
import json
from pathlib import Path
import tempfile
import unittest

import numpy as np
from PIL import Image

import check_layer_lab as lab
import make_layer_lab


class LayerTests(unittest.TestCase):
    def setUp(self):
        self.frames = {label: np.full((720, 1280), 32, np.uint8) for label in lab.STEPS}
        levels = {
            "nearoff": (32, 29, 45, 102), "faroff": (26, 18, 25, 96),
            "near": (12, 8, 15, 40), "far": (5, 3, 4, 5),
            "night": (62, 19, 9, 37), "midnight": (68, 23, 5, 32)
        }
        for shot, offsets in levels.items():
            for rect, amount in zip(lab.REGIONS.values(), offsets):
                x0, y0, x1, y1 = rect
                self.frames[shot][y0:y1, x0:x1] += amount

        for base in ("nightbase", "midbase"):
            for key in ("steam", "stack"):
                x, y, u, v = lab.REGIONS[key]
                self.frames[base][y:v, x:(x+u)//2] = 57
                self.frames[base][y:v, (x+u)//2:u] = 18

    def errors(self):
        return lab.check(lab.measure(self.frames))

    def test_acceptable_and_darker_smoke(self):
        self.assertEqual(self.errors(), [])
        x, y, u, v = lab.REGIONS["steam"]
        self.frames["far"][y:v, x:u] = 25
        self.assertEqual(lab.measure(self.frames)["far"]["steam"], 7)

    def test_emitter_can_be_darker_than_the_wall(self):
        x, y, u, v = lab.REGIONS["stack"]
        patch = self.frames["midnight"][y:v, x:u]
        patch.fill(22)
        self.assertEqual(self.errors(), [])
        patch.fill(0)
        self.assertTrue(self.errors())
        patch[:] = self.frames["midbase"][y:v, x:u] + 7
        self.assertTrue(self.errors())

    def test_missing_control(self):
        self.frames["midbase"].fill(32)
        self.assertTrue(self.errors())

    def test_protect_real_signal(self):
        for name, shot in (("beam", "far"), ("sprite", "nearoff"),
                           ("stack", "midnight"), ("steam", "faroff")):
            with self.subTest(name=name, shot=shot):
                x, y, u, v = lab.REGIONS[name]
                region = self.frames[shot][y:v, x:u]
                old = region.copy()
                base = {"nearoff": "nearbaseoff", "faroff": "farbaseoff",
                        "midnight": "midbase", "far": "nofx"}[shot]
                region[:] = self.frames[base][y:v, x:u]
                self.assertTrue(self.errors())
                region[:] = old

    def test_foreground_brightness_and_response(self):
        for name, shot in (("stack", "night"), ("steam", "far"), ("stack", "far"), ("beam", "far")):
            with self.subTest(name=name, shot=shot):
                x, y, u, v = lab.REGIONS[name]
                region = self.frames[shot][y:v, x:u]
                old = region.copy()
                region.fill(235)
                self.assertTrue(self.errors())
                region[:] = old

    def test_capture_provenance(self):
        with tempfile.TemporaryDirectory() as d:
            root = Path(d)
            report = dict(map="rpm_lab_layers", fov_desired=90, mode="960m",
                          backbuffer=[1280, 720], frame=[960, 540],
                          steps=[{"label": key} for key in lab.STEPS],
                          images=[name + ".png" for name in lab.STEPS])
            for name, img in self.frames.items():
                Image.fromarray(img).save(root / (name + ".png"))
            def read(**kw):
                (root / "summary.json").write_text(json.dumps({**report, **kw}), encoding="utf8")
                return lab.load(root)
            self.assertEqual(lab.check(lab.measure(read())), [])
            for change in ({"mode": "forward"}, {"fov_desired": 76}, {"frame": [1280, 720]},
                           {"images": ["near.png"] * len(lab.STEPS)},
                           {"images": ["../other.png", *report["images"][1:]]},
                           {"steps": list(reversed(report["steps"]))}):
                with self.assertRaises(ValueError):
                    read(**change)
            Image.new("L", (128, 72)).save(root / "near.png")
            with self.assertRaises(ValueError):
                read()

    def test_map_preserves_angular_scale(self):
        with tempfile.TemporaryDirectory() as d:
            output = Path(d) / "rpm_lab_layers.vmf"
            make_layer_lab.build().write(output)
            text = output.read_text(encoding="ascii")
            for name in ("env_beam", "env_sprite", "env_smokestack", "env_steam"):
                self.assertEqual(text.count(f'"classname" "{name}"'), 2)
            for name, angle in (("env_smokestack", "0 0 0"), ("env_steam", "-90 0 0")):
                for entity in text.split("entity\n"):
                    if f'"classname" "{name}"' in entity:
                        self.assertIn(f'"angles" "{angle}"', entity)
            for width in (10, 40):
                self.assertIn(f'"BoltWidth" "{width}"', text)


if __name__ == "__main__":
    unittest.main()
