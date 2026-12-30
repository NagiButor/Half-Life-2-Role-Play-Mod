"""The overview must not draw links from unmatched landmarks or stale graphs."""
from pathlib import Path
import struct
import tempfile
import unittest

from campaign_atlas import OPEN, exterior_xy, index_build, landmarks, read_graph, route_points


def ain(a=0, b=1, flags=1, revision=42):
    nodes = struct.pack("<2f53x", 100., 50.) + struct.pack("<2f53x", 3., 4.)
    return (struct.pack("<3i", 37, revision, 2)+nodes
            +struct.pack("<ihhB9xii", 1, a, b, flags, 7, 8))


def bsp(kind="info_landmark", repeat=1):
    kv = ('{\n"targetname" "rpm_gate"\n"classname" "'+kind+'"\n}\n')*repeat
    header = bytearray(1036)
    struct.pack_into("<4siii", header, 0, b"VBSP", 20, len(header), len(kv)+1)
    struct.pack_into("<i", header, 1032, 42)
    return bytes(header)+kv.encode()+b"\0"


class Atlas(unittest.TestCase):
    def test_exterior_scale_preserves_crossing_between_different_local_frames(self):
        world = {"cells": {"industrial": {"origin": (-34643,27557)},
                           "road": {"origin": (-8398,27557)}}}
        x,y = exterior_xy(world, "industrial", (11547,4987))
        self.assertEqual((x,y), exterior_xy(world, "road", (-14698,4987)))
        a,b = route_points(world, "road", [(-14698,4987),(-14698,10236)])
        self.assertAlmostEqual(a[1]-b[1], 5249*OPEN)
        self.assertEqual(a[0], b[0])
        for key, corners in (("road", [(-14698,-14434),(14697,14435)]),
                             ("industrial", [(-1410,-5184),(11547,9216)])):
            for u,v in route_points(world,key,corners):
                self.assertTrue(1490 < u < 1938 and 1006 < v < 1254)

    def test_graph_revision_hull_and_table_bounds(self):
        with tempfile.TemporaryDirectory() as d:
            p = Path(d)/"door.ain"
            for raw in (ain(-1), ain(0, 2), ain()[:-1], ain(revision=43), ain()[:14], b""):
                p.write_bytes(raw)
                with self.assertRaises(ValueError):
                    read_graph(p, 42)
            p.write_bytes(ain(flags=2))
            self.assertEqual(read_graph(p, 42), ([(100, 50), (3, 4)], []))
            p.write_bytes(ain(flags=3))
            self.assertEqual(read_graph(p, 42)[1], [(0, 1)])

    def test_pair_requires_real_landmarks(self):
        world = dict(cells={"a": {"map": "origin"}, "b": {"map": "end"}},
                     links={"gate": dict(a="a", b="b", landmark="rpm_gate")})
        with tempfile.TemporaryDirectory() as d:
            maps = Path(d)/"maps"
            (maps/"graphs").mkdir(parents=True)
            for name in ("origin", "end"):
                (maps/"graphs"/(name+".ain")).write_bytes(ain())
            (maps/"origin.bsp").write_bytes(bsp())
            self.assertFalse(index_build(Path(d), world)[1])
            target = maps/"end.bsp"
            target.write_bytes(bsp("prop_dynamic"))
            self.assertFalse(index_build(Path(d), world)[1])
            target.write_bytes(bsp())
            self.assertEqual(index_build(Path(d), world)[1], world["links"])
            for data in (bsp(repeat=2), bsp()[:-8], b"VBSP"):
                target.write_bytes(data)
                with self.assertRaises(ValueError):
                    landmarks(target)


if __name__ == "__main__":
    unittest.main()
