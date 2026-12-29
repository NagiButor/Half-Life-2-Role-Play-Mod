"""Synthetic traces test admission rules, never stand in for a game run."""
import tempfile
import json
import unittest
from pathlib import Path

import meridian
import meridian_concourse as hall

ROUTE = Path(__file__).with_name("meridian_c27_station.txt").read_text(encoding="utf-8")


def recording():
    timeline, rows = [], []
    for i, key in enumerate(hall.ORDER):
        for name in (key, f"setup{3+2*i}"):
            timeline.append(dict(label=name, frames=150, cut_frame=len(rows)))
            for j in range(1, 151):
                pose = hall.VIEWS.get(name, (0, 0, 0, 0, 0))
                if name == 'cross':
                    pose = (-355+max(0, 86*j/20-7), -1052, 0, -6, -90)
                x, y, z, pitch, yaw = pose
                rows.append(dict(frame=len(rows)+1, seconds=(len(rows)+1)/20, frame_ms=50,
                                 x=x, y=y, z=z, pitch=pitch, yaw=yaw))
    return timeline, rows


class Concourse(unittest.TestCase):
    def test_route_matches(self):
        route = meridian.prepare_route(ROUTE, True, True, 7, True, False)
        self.assertEqual(route.count('rpm_record_frames 300'), 1)
        self.assertEqual(route.count('+moveleft'), 1)
        self.assertEqual(route.count('-moveleft'), 1)
        for name, (x, y, z, pitch, yaw) in hall.VIEWS.items():
            line = next(s for s in route.splitlines() if f'BENCH_{name}' in s)
            self.assertIn(f'setpos {x} {y} ', line)
            self.assertIn(f'setang {pitch} {yaw} 0', line)

    def test_frame_accounting(self):
        markers, rows = recording()
        rows[0]['frame_ms'] = 81
        rows[150]['frame_ms'] = 302
        result = hall.analyze(markers, rows)
        self.assertEqual(result["total"]["frames"], 900)
        self.assertEqual(result["total"]["worst"]["frame_ms"], 81)
        self.assertAlmostEqual(result["distance_after_start"], 602)

    def test_hull_and_drift(self):
        with tempfile.TemporaryDirectory() as d:
            root = Path(d)
            (root/'hl2rpm').mkdir()
            (root/'summary.json').write_text(json.dumps({'map': 'c27_station'}))
            (root/'hl2rpm/console.log').write_text('setpos into world, use noclip to unstick yourself!')
            with self.assertRaisesRegex(ValueError, 'hull'):
                hall.verify(root)
        for i, key, offset in ((44, 'yaw', -2), (1596, 'x', -25), (1596, 'y', 20)):
            markers, rows = recording()
            rows[i][key] += offset
            with self.assertRaises(ValueError):
                hall.analyze(markers, rows)
        markers, rows = recording()
        with self.assertRaises(ValueError):
            hall.analyze(markers, rows[:-1])
        markers[2]['cut_frame'] -= 1
        with self.assertRaises(ValueError):
            hall.analyze(markers, rows)


if __name__ == "__main__":
    unittest.main()
