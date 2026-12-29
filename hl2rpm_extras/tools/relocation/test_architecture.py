"""Source construction invariants. These tests don't need an SDK installation."""
import math
import re
import tempfile
import unittest
from pathlib import Path

from architecture import District, axes, fit, out, sides
from build_campaign import check
from west import western_station


class Geometry(unittest.TestCase):
    def test_separate_details_and_solids(self):
        level = District()
        level.structural((-10, -64, -4), (10, 64, 0), sides(top="concrete/floor"))
        level.trim((-12, -64, 0), (-10, 64, 2), "metal/sill")
        level.finish()
        self.assertEqual((len(level.solids), len(level.entities), level.detail_count), (1, 1, 1))
        self.assertIn('"classname" "func_detail"', level.entities[0])
        with self.assertRaises(ValueError):
            level.trim((-12, -64, 0), (-10, 64, 2), "metal/second")
        with self.assertRaises(KeyError):
            sides(under="typo")

    def test_signed_faces_and_invalid_solids(self):
        level = District()
        level.prism("yz", ((0, 12), (0, 0), (24, 0)), -1, 1, "stone/rib")
        with self.assertRaises(ValueError):
            level.prism("yz", ((0, 0), (12, 7), (24, 0), (12, 34)), -1, 1, "stone/rib")
        with self.assertRaises(ValueError):
            level.brush((1, 1, 3), (1, 2, 5), "zero")
        with self.assertRaises(ValueError):
            level.entity("light", (1, 2, math.inf))

    def test_fit_and_orientation(self):
        face = [(-64, 0, 64), (64, 0, 64), (64, 0, 128), (-64, 0, 128)]
        name, u, v = axes(fit("station/sign", 512, 256), (0, 1, 0), face)
        self.assertEqual((name, u, v), ("station/sign", "[-1 0 0 256] 0.25", "[0 0 -1 0] 0.25"))

    def test_multiple_actions_from_same_event(self):
        level = District()
        level.entity("logic_relay", (0, 0, 12),
                     events=[out("OnTrigger", "gate", "Open"), out("OnTrigger", "sound", "PlaySound")])
        self.assertEqual(level.entities[0].count('"OnTrigger"'), 2)

    def test_compile_diagnostics(self):
        for log in ("**** leaked ****", "1 degenerate faces", "Error! prop_static using model x",
                    "Can't load model models/absent.mdl", "Brush 314: no visible sides"):
            with self.assertRaises(RuntimeError):
                check("test", log)
        check("test", "Setting up ray-trace acceleration structure... Done\n0 degenerate faces")

    def test_station_is_repeatable_and_standalone(self):
        with tempfile.TemporaryDirectory() as tmp:
            file = Path(tmp)/"c27_station.vmf"
            report = western_station().write(file)
            data = file.read_text(encoding="ascii")
            self.assertEqual(data.count('"classname" "info_player_start"'), 1)
            self.assertIn('"classname" "sky_camera"', data)
            self.assertIn('"classname" "func_movelinear"', data)
            self.assertNotIn("rpm_gate_", data)
            # The receiver model already contains the offset to the hook.
            # The station keeps just one handset for the two street phones.
            phones = {}
            for prop in re.findall(r'(?ms)^entity\s*\{(.*?)^\}', data):
                kv = dict(re.findall(r'"(model|origin|angles|solid|targetname|classname)"\s+"([^"]+)"', prop))
                model = kv.get("model", "")
                # Walk from the stair landing to within use range of the call button.
                # Allow a 16 HU player hull and another 20 for furniture near the aisle.
                if kv.get("classname", "").startswith("prop_") and kv.get("solid", "6") != "0":
                    x, y, z = map(float, kv["origin"].split())
                    self.assertFalse(abs(x+511) < 36 and -1090 < y < -862 and -5 < z < 80,
                                     f"{model} blocks the payphone walk-up at {kv['origin']}")
                if kv.get("targetname") == "ws_payphone":
                    self.assertEqual(kv["origin"], "-511 -1116 51")
                if "/payphone" in model:
                    phones.setdefault(model.split("/")[-1], []).append((kv["origin"], kv["angles"]))
            self.assertEqual(len(phones["payphone001a.mdl"]), 2)
            self.assertEqual(len(phones["payphone_reciever001a.mdl"]), 1)
            self.assertIn(phones["payphone_reciever001a.mdl"][0], phones["payphone001a.mdl"])
            self.assertIn("city27/rail/west", report["materials"])
            self.assertEqual(report, western_station().write(file))
            self.assertEqual(data, file.read_text(encoding="ascii"))


if __name__ == "__main__":
    unittest.main()
