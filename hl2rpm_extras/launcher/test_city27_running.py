"""Verify a runtime report against disposable DLL, sign-on and map fixtures."""
from pathlib import Path
import os
import tempfile
import unittest

import city27_running as live


class Running(unittest.TestCase):
    def setUp(self):
        tmp = tempfile.TemporaryDirectory()
        self.addCleanup(tmp.cleanup)
        self.mod = Path(tmp.name).resolve() / "hl2rpm"
        self.files = {}
        paths = []
        for name in ("client", "server", "game_shader_dx9", "station"):
            rel = "maps/c27_station.bsp" if name == "station" else "bin/x64/"+name+".dll"
            p = self.mod / rel
            p.parent.mkdir(parents=True, exist_ok=True)
            p.write_bytes(name.encode())
            os.utime(p, (1700000012, 1700000012))
            self.files[rel] = live.release.deploy.fingerprint(p)
            if p.suffix == ".dll":
                paths.append(str(p))
        self.process = dict(steam=True, pid=337, paths=paths, executable="hl2_win64.exe", started_ms=1700000015000)
        self.header = self.mod / "demoheader.tmp"
        self.header.write_bytes(b"hl2rpm\0c27_station\0other\0maps\\c27_station.bsp\0")

    def check(self, level="c27_station", **changes):
        return live.inspect_game(self.mod, self.files, {**self.process, **changes}, level, 337)

    def test_menu_then_station(self):
        self.assertNotIn("signon", self.check(None))
        data = self.check(paths=list(reversed(self.process["paths"])))
        self.assertEqual(data["signon"]["bsp"]["sha256"], self.files["maps/c27_station.bsp"])
        self.assertEqual(len(data["modules"]), 3)
        self.assertNotIn("paths", data)

    def test_wrong_game_or_mixed_modules(self):
        modules = self.process["paths"]
        for changes in (dict(pid=401), dict(steam=False), dict(paths=modules[:2]),
                        dict(paths=[*modules, modules[0]]), dict(executable="hl2.exe"),
                        dict(paths=[*modules[:2], str(self.mod.parent / "game_shader_dx9.dll")])):
            with self.subTest(changes=changes), self.assertRaises(ValueError):
                self.check(None, **changes)

    def test_swapping_a_file_invalidates_the_record(self):
        path = Path(self.process["paths"][0])
        os.utime(path, (1700000020, 1700000020))
        with self.assertRaisesRegex(ValueError, "after startup"):
            self.check()
        path.write_bytes(b"old")
        os.utime(path, (1700000010, 1700000010))
        with self.assertRaisesRegex(ValueError, "Wrong installed file"):
            self.check()

    def test_wrong_level_stale_signon_or_replaced_bsp(self):
        with self.assertRaisesRegex(ValueError, "sign-on"):
            self.check("c27_square")
        packet = self.header.read_bytes()
        self.header.write_bytes(packet * 2)
        with self.assertRaisesRegex(ValueError, "sign-on"):
            self.check()
        self.header.write_bytes(packet)
        os.utime(self.header, (1700000013, 1700000013))
        with self.assertRaisesRegex(ValueError, "predates"):
            self.check()
        self.header.write_bytes(packet)
        (self.mod / "maps/c27_station.bsp").write_bytes(b"other")
        with self.assertRaisesRegex(ValueError, "Wrong installed file"):
            self.check()


if __name__ == "__main__":
    unittest.main()
