"""The benchmarks and the playable preview share this Source search path."""

import re
import tempfile
import unittest
from pathlib import Path

from meridian import bootstrap_files, mount_game


PATHS = """
    game+mod+addon "|gameinfo_path|custom/*"
    game+mod+mod_write+default_write_path "|gameinfo_path|."
    gamebin "|gameinfo_path|bin"
    game+mod "|gameinfo_path|testmaps"
    game+mod "|gameinfo_path|../mapbase_episodic"
    game+mod "|gameinfo_path|../mapbase_hl2/content/stuff.vpk"
"""


class SearchPathTest(unittest.TestCase):
    def test_continue_only_sees_preview(self):
        with tempfile.TemporaryDirectory() as root:
            mod = Path(root) / "installed game"
            mod.mkdir()
            info = mod / "gameinfo.txt"
            info.write_text(PATHS)
            mounted = mount_game(mod)
            paths = re.findall(r'(?m)^[ \t]*([\w+]+)[ \t]+"([^"]+)"', mounted)
            self.assertEqual([path for ids, path in paths if "mod" in ids.split("+")], ["|gameinfo_path|."])
            self.assertIn(("game", mod.as_posix()), paths)
            self.assertIn(("game+addon", mod.as_posix() + "/custom/*"), paths)
            self.assertIn(("game", Path(root).as_posix() + "/mapbase_hl2/content/stuff.vpk"), paths)
            info.write_text(PATHS + '    mod "X:/unexpected"\n')
            with self.assertRaises(ValueError):
                mount_game(mod)

    def test_bootstrap_preserves_mapbase_priority_and_omits_config(self):
        with tempfile.TemporaryDirectory() as root:
            mod = Path(root) / "hl2rpm"
            ep = Path(root) / "mapbase_episodic"
            base = Path(root) / "mapbase_hl2"
            for source, files in ((mod, ("valve.rc", "config.cfg")),
                                  (ep, ("skill_manifest.cfg", "skill_episodic.cfg")),
                                  (base, ("skill_manifest.cfg", "skill.cfg"))):
                (source / "cfg").mkdir(parents=True)
                for name in files:
                    (source / "cfg" / name).touch()
            files = bootstrap_files(mod)
            self.assertEqual(files[Path("cfg/valve.rc")], mod / "cfg/valve.rc")
            self.assertEqual(files[Path("cfg/skill_manifest.cfg")], ep / "cfg/skill_manifest.cfg")
            self.assertIn(Path("cfg/skill.cfg"), files)
            self.assertNotIn(Path("cfg/config.cfg"), files)
