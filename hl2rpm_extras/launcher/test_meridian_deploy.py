"""Exercise a local install/rollback on a synthetic mod, never the Steam library."""
from pathlib import Path
from tempfile import TemporaryDirectory
from unittest.mock import patch
import json
import unittest

import meridian_deploy as md


class RuntimeInstall(unittest.TestCase):
    def setUp(self):
        tmp = TemporaryDirectory()
        self.addCleanup(tmp.cleanup)
        base = Path(tmp.name).resolve()
        self.mod = base/"mod"
        self.build = base/"stage"
        self.backup = base/"backup"
        self.game = Path("bin/x64/client.dll")
        self.asset = Path("materials/hl2rpm/weather/meridian_noise.vtf")
        self.cfg = Path("cfg/config.cfg")
        self.old = b"old DLL"
        self.pe = b"MZ" + b"-"*58 + bytes((64, 0, 0, 0)) + b"PE\0\0\x64\x86"
        for tag in (self.mod, self.build):
            (tag/"bin/x64").mkdir(parents=True)
        (self.mod/self.game).write_bytes(self.old)
        (self.mod/"gameinfo.txt").write_text("dummy mod")
        (self.mod/"cfg").mkdir()
        (self.mod/self.cfg).write_text("r_deferred 0")
        (self.build/self.asset).parent.mkdir(parents=True)
        (self.build/self.asset).write_bytes(b"runtime asset")
        for dll in md.DLLS:
            (self.build/f"bin/x64/{dll}.dll").write_bytes(self.pe)
        self.manifest = {p.relative_to(self.build).as_posix(): md.digest(p)
                         for p in self.build.rglob("*") if p.is_file()}
        (self.build/"files.json").write_text(json.dumps(self.manifest))
        sub = patch("meridian_deploy.subprocess.check_output", return_value=b"")
        sub.start()
        self.addCleanup(sub.stop)

    def install(self, apply=True):
        return md.install(self.build, self.mod, self.backup, apply)

    def test_restore(self):
        self.assertEqual(len(self.install(False)), 4)
        self.assertFalse(self.backup.exists())
        self.install()
        self.assertEqual((self.mod/self.game).read_bytes(), self.pe)
        self.assertEqual((self.backup/self.game).read_bytes(), self.old)
        self.assertEqual(len(md.restore(self.backup, self.mod, True)), 4)
        self.assertFalse((self.mod/self.asset).exists())
        self.assertEqual((self.mod/self.game).read_bytes(), self.old)
        self.assertEqual((self.mod/self.cfg).read_text(), "r_deferred 0")
        self.assertEqual(md.restore(self.backup, self.mod, True), [])

    def test_damage(self):
        (self.build/self.game).write_bytes(b"incomplete file")
        with self.assertRaises(ValueError):
            self.install()
        self.assertEqual((self.mod/self.game).read_bytes(), self.old)
        self.assertFalse(self.backup.exists())

    def test_paths(self):
        for name in ("cfg/config.cfg", "/bin/x64/client.dll", "bin/../bin/x64/client.dll",
                     "save/slot.rpmsav", "scripts/meridian_cells.txt:extra"):
            with self.assertRaises(ValueError):
                md.safe_path(self.mod, name)

    def test_user_changes(self):
        self.install()
        (self.mod/self.game).write_bytes(b"other build")
        with self.assertRaises(RuntimeError):
            md.restore(self.backup, self.mod, True)
        self.assertEqual((self.mod/self.game).read_bytes(), b"other build")
        self.assertTrue((self.mod/self.asset).is_file())

    def test_interrupted_copy(self):
        real = md.atomic_copy

        def fail(src, dst, sha):
            if self.build in src.parents and dst.name == "server.dll":
                raise OSError("locked")
            return real(src, dst, sha)

        with patch("meridian_deploy.atomic_copy", side_effect=fail):
            with self.assertRaises(OSError):
                self.install()
        self.assertEqual((self.mod/self.game).read_bytes(), self.old)
        self.assertFalse((self.mod/self.asset).exists())


if __name__ == "__main__":
    unittest.main()
