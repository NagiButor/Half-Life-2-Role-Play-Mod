"""Use MAPBASE_WEATHER_ARCHIVE to include the local game archive in the run."""
from contextlib import redirect_stdout
from io import StringIO
import os
from pathlib import Path
import tempfile
import unittest

from check_weather_pcf import check, graph, weather


def sample(index=1, count=36):
    root = weather.Element("DmeParticleSystemDefinition", "Test")
    emitters = [weather.Element("DmeParticleOperator", "Emitter") for _ in range(2)]
    for item in emitters:
        item.set("emission_rate", count, "int")
    root.set("emitters", emitters, "element_array")
    root.set("primary", emitters[index], "element")
    return weather.DMX("", 2, [root, *emitters])


class ParticleSourceTests(unittest.TestCase):
    def test_compare_properties_and_references_but_ignore_guids(self):
        self.assertEqual(graph(sample()), graph(sample()))
        self.assertNotEqual(graph(sample()), graph(sample(0)))
        self.assertNotEqual(graph(sample()), graph(sample(count=18)))

    def test_missing_mod(self):
        with tempfile.TemporaryDirectory() as folder:
            root = Path(folder)
            with self.assertRaisesRegex(ValueError, "gameinfo"):
                check(root, create=True)
            self.assertFalse((root / "particles").exists())

    @unittest.skipUnless(os.getenv("MAPBASE_WEATHER_ARCHIVE"), "Requires a local Mapbase VPK")
    def test_create_missing_and_preserve_an_edit(self):
        archive = Path(os.environ["MAPBASE_WEATHER_ARCHIVE"])
        with tempfile.TemporaryDirectory() as folder, redirect_stdout(StringIO()):
            root = Path(folder)
            (root / "gameinfo.txt").touch()
            target = root / "particles/hl2rpm_weather.pcf"
            with self.assertRaisesRegex(FileNotFoundError, "create-missing"):
                check(root, archive)
            self.assertFalse(target.exists())
            check(root, archive, create=True)
            first = target.read_bytes()
            check(root, archive, create=True)
            self.assertEqual(first, target.read_bytes())
            changed = first.replace(b"hl2rpm_snow", b"hl2rpm_snox")
            self.assertNotEqual(first, changed)
            target.write_bytes(changed)
            with self.assertRaisesRegex(ValueError, "differs"):
                check(root, archive, create=True)
            self.assertEqual(changed, target.read_bytes())
