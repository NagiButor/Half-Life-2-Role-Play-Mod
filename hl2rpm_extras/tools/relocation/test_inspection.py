"""Contracts between the VMF writer, BSP lighting and checkpoint fixtures."""
from pathlib import Path
from tempfile import TemporaryDirectory
import unittest

from architecture import District
from market_gate import throat
from world.meridian_bake import BSP, TAG


class InspectionLighting(unittest.TestCase):
    def test_gate_keeps_baked_fill_and_two_local_cones(self):
        m = District()
        throat(m, -48)
        self.assertTrue(m.mixed_lights)
        cones = [e for e in m.entities if '"classname" "light_deferred"' in e]
        self.assertEqual(len(cones), 2)
        for e in cones:
            self.assertIn('"light_type" "1"', e)
            self.assertIn('"spawnflags" "3"', e)   # on + shadow, no fog
            self.assertIn('"vis_range" "360"', e)
        self.assertTrue(any('"classname" "light_spot"' in e for e in m.entities))

    def test_opt_in_is_per_map_and_changes_revision(self):
        with TemporaryDirectory() as folder:
            revisions = []
            for mixed in (False, True, False):
                m = District()
                if mixed:
                    m.mixed_lights = True
                vmf = Path(folder)/"light.vmf"
                revisions.append(m.write(vmf)["revision"])
                self.assertEqual('"_meridian_hybrid" "1"' in vmf.read_text(), mixed)
            self.assertNotEqual(revisions[0], revisions[1])
            self.assertEqual(revisions[0], revisions[2])

    def test_only_worldspawn_can_allow_mixed_baking(self):
        world = b'{\n"classname" "worldspawn"\n'
        lamp = b'}\n{\n"classname" "light_deferred_spot"\n'
        tag = b'"_meridian_hybrid" "1"\n'
        def mark(a, b):
            # mark() only reads the uncompressed entities lump.
            bsp = BSP.__new__(BSP)
            bsp.blocks = {0: world + a + lamp + b + b'}\n\0'}
            bsp.mark()
            return bsp.blocks[0]
        for a, b in ((b"", b""), (b"", tag), (tag.replace(b'1', b'0'), b"")):
            with self.assertRaises(ValueError):
                mark(a, b)
        self.assertIn(TAG, mark(tag, b""))
        with self.assertRaises(ValueError):
            mark(tag, b'"style" "63"\n')
        world = world.replace(b"worldspawn", b"info_target")
        with self.assertRaises(ValueError):
            mark(tag, b"")
