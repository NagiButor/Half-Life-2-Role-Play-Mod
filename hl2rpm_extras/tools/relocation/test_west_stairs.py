"""Check both railings against the treads actually requested by the hall."""
import re
import unittest
from unittest.mock import patch

from architecture import District
import foundry
import west
import west_stairs as rail


class Railings(unittest.TestCase):
    def test_platform_door_clears_the_return_walk(self):
        # Position measured at the jamb, after a continuous 180 degree
        # turn on the landing. A standing hull used to stop at x=640.
        edge = -320.8125
        lo, hi = west.GALLERY_DOOR
        self.assertLessEqual(lo, edge-16)
        self.assertGreaterEqual(hi, edge+16+4)

    def test_post_centres_and_passage(self):
        m = District()
        with patch.object(west, "stairs", wraps=west.stairs) as make:
            west.gallery_stairs(m)
        self.assertEqual(len(make.call_args_list), 3)
        parts = (("stair_loop", rail.LOWER), ("stair_loop", rail.UPPER),
                 ("service_rail", rail.SERVICE))
        for call, (key, span) in zip(make.call_args_list, parts):
            _, axis, start, end, left, right, low, high, count = call.args
            self.assertIsNone(call.kwargs.get("handrail"))
            prop, = (dict(re.findall(r'"(\w+)" "([^"]*)"', e))
                     for e in m.entities if foundry.path(key) in e)
            self.assertEqual(prop["solid"], "6")
            self.assertEqual(prop["classname"], "prop_static")
            x, y, z = map(float, prop["origin"].split())
            yaw = float(prop["angles"].split()[1])
            self.assertEqual(yaw, 90 if axis == "y" else 0)
            # At the widest foot casting there is still room for an
            # unassisted player to pass a second standing hull in the
            # public lane. The narrower return keeps a full hull clear.
            for i in range(count):
                u, v, w = rail.tread(span, i)
                along, across = (y+u, x-v) if yaw else (x+u, y+v)
                self.assertAlmostEqual(along, start+(end-start)*(i+.5)/count)
                self.assertAlmostEqual(w+z, low+(high-low)*(i+1)/count)
                self.assertGreater(min(right-across, across-left), 3.65)
                clearance = max(right-across, across-left)-3.65
                self.assertGreater(clearance, 64 if span == rail.LOWER else 40)
            with self.assertRaises(ValueError):
                rail.tread(span, count)
        self.assertEqual(foundry.COMPOUND_HULLS["stair_loop"], 3)
        self.assertGreater(832, 676+rail.TANGENT-rail.RADIUS)
        self.assertLess(676+rail.TANGENT+rail.RADIUS+4, 960-2*32)

    def test_wood_has_identical_seams_at_each_lod(self):
        for facets in (16, 10, 6):
            lengths = [0, 29, 57, 86, 115, 144, 159, 173, 178]
            lengths += [184+53*i/facets for i in range(facets+1)]
            lengths += [243, 248, 262, 290, 318, 346, 374, 402, 430]
            vs = rail.grain(lengths)
            self.assertEqual(len(vs), len(lengths))
            signs = []
            for a, b, u, v in zip(lengths, lengths[1:], vs, vs[1:]):
                slope = abs(v-u)/(b-a)
                self.assertTrue(.006 < slope < .011)
                if not signs or signs[-1][0] != (v > u):
                    signs.append((v > u, a))
            self.assertEqual([j for _, j in signs], [0, 57, 115, 173, 248, 318, 374])

    def test_stair_sheet_takes_the_same_uv_across_each_front_edge(self):
        from architecture import SIDES, axes
        from civic import stair_finish

        def sample(mat, normal, point):
            def tex(axis):
                x,y,z,shift,scale = map(float, axis.replace("[","").replace("]","").split())
                return sum(a*b for a,b in zip((x,y,z),point))/scale+shift
            _, u, v = axes(mat, normal, [])
            return tex(u) % 512, tex(v) % 128

        for axis, start, run, rise, width, count, face in (
                ("x", 676, 12, 8, -337, 13, "west"),
                ("x", 832, -12, 7, -452, 14, "east"),
                ("y", -846, 12, 202/26, -766, 26, "south"),
                ("y", 846, -12, 202/26, -766, 26, "north")):
            def coord(a,b,c):
                return (a,b,c) if axis == "x" else (b,a,c)
            for i in range(count):
                lip = start+run*i
                top = (i+1)*rise+(104 if face == "east" else 0)
                mats = stair_finish("atlas", axis, lip, run, top, width)
                up = (0,0,1)
                n = coord(-1 if run > 0 else 1,0,0)
                for cross in (width-23,width,width+23):
                    p = coord(lip,cross,top)
                    u, v = sample(mats[0],up,p)
                    s, t = sample(mats[SIDES.index(face)],n,p)
                    self.assertAlmostEqual(u,s)
                    # Hammer writes shifts to five decimal places.
                    self.assertAlmostEqual(v,t,delta=1e-5)
                    self.assertAlmostEqual(v,48)
                    self.assertAlmostEqual(abs(u-256),abs(cross-width)*4)
                    _, back = sample(mats[0],up,coord(lip+run*.75,cross,top))
                    self.assertAlmostEqual(back,12)
