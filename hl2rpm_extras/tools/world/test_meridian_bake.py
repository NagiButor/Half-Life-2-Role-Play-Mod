"""Regression tests for the optional VRAD layer compiler. No game installation required."""
import struct
import unittest

import numpy as np

from meridian_bake import BSP, FACE_BYTES, GAMELUMP, PAK, TAG, combine, face_info, linear, pack, verify


def sample(brightness, styles=(0, 32), bump=False):
    blob = bytearray(1036)
    struct.pack_into("<4sI", blob, 0, b"VBSP", 20)

    def lump(index, data):
        struct.pack_into("<4I", blob, 8 + index*16, len(blob), len(data), 0, 0)
        blob.extend(data)
        blob.extend(b"\0" * (-len(blob) % 4))

    lump(0, b'{\n"classname" "worldspawn"\n}\n{\n"classname" "light_environment"\n'
            b'"_light" "255 240 200 300"\n"_ambient" "220 170 120 35"\n}\n\0')
    lump(6, bytes(64) + struct.pack("<II", 0x800 if bump else 0, 1))
    face = bytearray(FACE_BYTES)
    face[16:20] = bytes(styles).ljust(4, b"\xff")
    struct.pack_into("<i", face, 20, 4*len(styles))
    struct.pack_into("<ii", face, 36, 1, 1)
    lump(7, face)
    colors = [brightness if k == 0 else 100 + k for k in styles]
    values = [pack(np.full((1, 3), n)) for n in colors]
    averages = [pack(np.full((1, 3), n*.5)) for n in reversed(colors)]
    lump(8, b"".join(averages + [v * (16 if bump else 4) for v in values]))
    lump(GAMELUMP, struct.pack("<i4sHHII", 1, b"prps", 0, 10, len(blob)+20, 5) + b"props")
    lump(PAK, b"fixtures")
    return BSP(bytes(blob))


class BakeTests(unittest.TestCase):
    def test_packing(self):
        rgb = np.array([[0, 0, 0], [.01, .003, .03], [3, 6, 1000], [255, 0, 9]])
        error = np.abs(linear(pack(rgb)) - rgb)
        self.assertTrue(np.all(error.max(axis=1) <= rgb.max(axis=1)/255 + 1e-9))

    def test_separation(self):
        for bump in (False, True):
            day = sample(192, bump=bump)
            stats = combine(day, sample(48, bump=bump), sample(80, bump=bump))[0]
            blob = day.encode()
            output = BSP(blob)
            self.assertEqual(stats["ambient"], 1)
            self.assertIn(TAG, output.blocks[0])
            self.assertEqual(output.blocks[PAK], b"fixtures")
            ptr = struct.unpack_from("<I", output.blocks[GAMELUMP], 12)[0]
            self.assertEqual(blob[ptr:ptr+5], b"props")
            verify(day, output)
            info = face_info(output.blocks[7], output.blocks[6], len(output.blocks[8]), derived=True)
            self.assertEqual(info.styles, [0, 32, 62, 63])
            self.assertEqual(info.count, 16 if bump else 4)
            for style, expected in [(0, 48), (32, 132), (62, 32), (63, 112)]:
                colors = linear(info.layer(output.blocks[8], style))
                self.assertEqual(colors[0, 0], expected/2)
                np.testing.assert_array_equal(colors[1:], expected)

    def test_variants(self):
        for ambient in [True, False]:
            world = sample(10)
            world.variant(ambient)
            self.assertEqual(b"light_environment" in world.blocks[0], ambient)
            if ambient:
                self.assertIn(b'"_light" "0 0 0 0"', world.blocks[0])
                self.assertIn(b'"_ambient" "220 170 120 35"', world.blocks[0])

    def test_full_or_reserved(self):
        world = sample(192, styles=(0, 32, 33, 34))
        original_data = world.blocks[8]
        stats = combine(world, sample(48), None)[0]
        self.assertEqual(stats["full"], 1)
        self.assertEqual(world.blocks[8], original_data)
        with self.assertRaises(ValueError):
            combine(sample(192, styles=(0, 62)), sample(48), None)
        with self.assertRaises(ValueError):
            combine(sample(192), sample(48, bump=True), None)

    def test_reject_invalid(self):
        source = bytearray(sample(192).encode())
        with self.assertRaises(ValueError):
            BSP(source[:-80])
        struct.pack_into("<I", source, 8 + 16*8 + 12, 100)
        with self.assertRaises(ValueError):
            BSP(source)


if __name__ == "__main__":
    unittest.main()
