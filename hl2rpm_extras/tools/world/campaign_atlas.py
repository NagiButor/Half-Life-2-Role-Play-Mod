"""Draw the production plan beside the network in a specific staged build.

Use real chart anchors from world_layout and the BSP entity and AIN tables.
A planned district rectangle is never treated as an explored area. The small
graphs describe human ground AI links, not walls, floor area or quest access.
"""
from __future__ import annotations

import argparse
import json
from functools import lru_cache
import math
from pathlib import Path
import re
import struct

from PIL import Image, ImageDraw, ImageFont

from meridian_cells import project, ROOT

PAPER = "#F4F1E9"
INK, MUTED, RULE = "#182D31", "#465E60", "#B5C2BB"
LIVE, STOP, TRAIN = "#00695D", "#A73E20", "#65518F"
PLAN = {"city": "#D4E1E0", "belt": "#E2DBCB", "waste": "#E0E6D3"}
LABEL = dict(station="Западный вокзал", square="Площадь", luggage="Багажное отделение",
             nine="Канал № 9", landing="Подъезд C", pump="Насосная", dispatch="Почта",
             chemist="Аптека", industrial="Газовый завод", wash="Прачечная")


def read_graph(path, revision):
    data = path.read_bytes()
    if len(data) < 12:
        raise ValueError(f"Missing AIN header in {path}")
    v, rev, n = struct.unpack_from("<3i", data)
    if v != 37 or rev != revision or n <= 0:
        raise ValueError(f"Stale or missing NPC navigation in {path}")
    # SDK v37 has 61-byte nodes, 14-byte links and one Hammer id per node.
    start = 12+n*61
    if start+4+n*4 > len(data):
        raise ValueError(f"Truncated NPC navigation in {path}")
    count, = struct.unpack_from("<i", data, start)
    if count < 0 or start + 4 + count*14 + n*4 != len(data):
        raise ValueError(f"Inconsistent link count in {path}")
    nodes = [struct.unpack_from("<2f", data, 12+i*61) for i in range(n)]
    if any(not math.isfinite(t) for point in nodes for t in point):
        raise ValueError(f"Invalid node position in {path}")
    edges = []
    for i in range(count):
        a, b, human = struct.unpack_from("<hhB", data, start+4+i*14)
        if not (0 <= a < n and 0 <= b < n):
            raise ValueError(f"Link {i} references missing nodes in {path}")
        if human & 1:
            edges.append((a, b))
    return nodes, edges


def landmarks(path):
    """Only actual info_landmarks count as arrival points for a link."""
    with path.open("rb") as f:
        header = f.read(1036)
        if len(header) != 1036 or header[:4] != b"VBSP":
            raise ValueError(f"Invalid Source BSP header in {path}")
        offset, length = struct.unpack_from("<ii", header, 8)
        revision, = struct.unpack_from("<i", header, 1032)
        if offset < len(header) or length < 1 or offset+length > path.stat().st_size:
            raise ValueError(f"Invalid entity lump in {path}")
        f.seek(offset)
        kv = f.read(length).decode("latin1")
    if kv.startswith("LZMA"):
        raise ValueError(f"Use the uncompressed campaign BSP for {path}")
    names = set()
    for block in re.findall(r'^\{\s*(.*?)^\}', kv, re.M | re.S):
        entity = dict(re.findall(r'^[ \t]*"([^"]+)"\s*"([^"]*)"', block, re.M))
        if entity.get("classname") == "info_landmark" and entity.get("targetname"):
            name = entity["targetname"]
            if name in names:
                raise ValueError(f"Ambiguous landmark {name} in {path}")
            names.add(name)
    return revision, names


def index_build(game, world):
    graphs, targets = {}, {}
    for key, cell in world["cells"].items():
        name = cell["map"]
        path = game / "maps" / (name+".bsp")
        if not path.is_file():
            continue
        revision, targets[key] = landmarks(path)
        graphs[key] = read_graph(game / "maps" / "graphs" / (name+".ain"), revision)
    active = {}
    for key, edge in world["links"].items():
        if all(edge["landmark"] in targets.get(cell, ()) for cell in (edge["a"], edge["b"])):
            active[key] = edge
    return graphs, active


class Sheet:
    def __init__(self, fonts):
        self.fonts = fonts
        self.page = Image.new("RGB", (2160*2, 1380*2), PAPER)
        self.pen = ImageDraw.Draw(self.page)

    @lru_cache(maxsize=40)
    def font(self, size, bold):
        return ImageFont.truetype(str(self.fonts[bold]), size*2)

    def text(self, x, y, s, size=22, color=INK, bold=False, anchor="lm"):
        self.pen.text((round(2*x), round(2*y)), s, anchor=anchor, font=self.font(size, bold), fill=color)

    def line(self, points, color=RULE, width=1):
        self.pen.line([(round(x*2), round(y*2)) for x, y in points], color, round(width*2), joint="curve")

    def box(self, a, b, color):
        self.pen.rectangle(tuple(round(v*2) for v in (*a, *b)), fill=color)

    def disc(self, centre, r, color):
        x, y = centre
        self.pen.ellipse(tuple(round(v*2) for v in (x-r, y-r, x+r, y+r)), fill=color)

    def track(self, route, color=TRAIN):
        for p, q in zip(route, route[1:]):
            length = math.dist(p, q)
            for i in range(0, int(length), 14):
                self.line([tuple(a+(b-a)*t/length for a, b in zip(p, q))
                           for t in (i, min(length, i+8))], color, 3)

    def save(self, path):
        self.page.resize((2160, 1380), Image.Resampling.LANCZOS).save(path)


def districts(d, layout, world, graphs):
    unit = world["hu_per_m"]
    scale = .382
    def xy(x, y):
        return 54+(1500+x)*scale, 231+(1360-y)*scale
    for region in layout["maps"]:
        key = region["id"]
        x, y, x1, y1 = region["rect"]
        a, b = xy(x, y1), xy(x1, y)
        d.box((a[0]+2, a[1]+2), (b[0]-2, b[1]-2), PLAN[region["kind"]])
        label = {"road": "Дорога к городу", "quarantine": "Карантин · Буда", "danube_flats": "Отмель Дуная",
                 "apartments": "Жилой квартал", "airbase": "Аэродром", "fields": "Поля и совхоз"}.get(key, region["name"])
        d.text(a[0]+11, a[1]+24, label, 15 if b[0]-a[0] < 155 else 20, INK, True)
        d.text(a[0]+11, a[1]+47, f"{x1-x} × {y1-y} м", 15, MUTED)
    for edge in layout["transitions"]:
        p = xy(*edge["at"])
        d.disc(p, 6, PAPER)
        d.disc(p, 4, MUTED)
    for key, (nodes, edges) in graphs.items():
        ox, oy = world["cells"][key]["origin"]
        points = [xy((ox+x)/unit, (oy+y)/unit) for x, y in nodes]
        for a, b in edges:
            d.line([points[a], points[b]], LIVE, 1.7)
        for p in points:
            d.disc(p, .95, LIVE)
    x, y = xy(0, 0)
    d.line([(x-7, y), (x+7, y)], INK, 2)
    d.line([(x, y-7), (x, y+7)], INK, 2)
    d.text(x-8, y+20, "Цитадель", 16, MUTED, anchor="mm")
    d.line([(60, 1281), (60+500*scale, 1281)], INK, 3)
    for x in (60, 60+250*scale, 60+500*scale):
        d.line([(x, 1274), (x, 1287)], INK, 2)
    d.text(270, 1280, "500 м", 19, INK, True)
    d.text(412, 1280, "Восток ↑     Юг →", 19, MUTED)
    d.text(712, 1280, "Размеры ячеек по плану", 19, MUTED)

# This inset is topological. Keep one scale for every AIN so narrow
# passages never look like an entire district.
POSITIONS = dict(station=(1520, 298), luggage=(1920, 298),
                 square=(1520, 506), chemist=(1920, 506),
                 nine=(1520, 721), pump=(1920, 721),
                 dispatch=(1520, 949), landing=(1920, 949),
                 industrial=(1520, 1171), wash=(1920, 1171))


def network(d, layout, world, graphs, active):
    if graphs.keys() != POSITIONS.keys():
        raise ValueError("Update the inset to show the maps in this build")
    interiors = {it["id"] for it in layout["interiors"]}
    # The arches denote separate doors, not bidirectional street links.
    seen = {}
    for key, edge in active.items():
        if edge["kind"] == "ride":
            continue
        a, b = edge["a"], edge["b"]
        lane = seen.get((a, b), 0)
        seen[a, b] = lane+1
        x, y = POSITIONS[a]
        u, v = POSITIONS[b]
        if x == u:
            d.line([(x-96, y+38), (x-120, y+62), (x-120, v-58), (x-93, v-31)], LIVE, 3)
        elif y == v:
            h = y-6+lane*13
            d.line([(x+119, h), (u-113, h)], LIVE, 3)
        else:
            d.line([(x+119, y+27+lane*13), (1722, y+27+lane*13),
                    (1790, v-24+lane*13), (u-113, v-24+lane*13)], LIVE, 3)

    if "d_ride_mail" in active:
        d.track([(1398, 506), (1341, 506), (1341, 949), (1405, 949)])
        d.line([(1393, 941), (1405, 949), (1393, 957)], TRAIN, 3)
        d.text(1280, 907, "12 мин", 18, TRAIN, True, "mm")
    if {"d_ride_works", "d_ride_west"} <= active.keys():
        d.track([(1398, 298), (1208, 298), (1208, 1171), (1403, 1171)])
        for y in (298, 1171):
            d.line([(1387, y-8), (1399, y), (1387, y+8)], TRAIN, 3)
        d.text(1263, 260, "17 мин", 20, TRAIN, True, "mm")
        d.text(1287, 1133, "17 мин", 20, TRAIN, True, "mm")

    scale = .045
    for key, (nodes, edges) in graphs.items():
        x, y = POSITIONS[key]
        (x0, x1), (y0, y1) = [(min(r), max(r)) for r in zip(*nodes)]
        points = [(x+scale*(px-.5*(x0+x1)), y-scale*(py-.5*(y0+y1))) for px, py in nodes]
        color = LIVE if key not in interiors else MUTED
        for a, b in edges:
            d.line([points[a], points[b]], "#7BA59F" if key not in interiors else "#9AABA9", 1)
        for p in points:
            d.disc(p, 2.15, color)
        dx, dy = (round(s/world["hu_per_m"]) for s in (x1-x0, y1-y0))
        d.text(x, y+86, LABEL[key], 22, color, True, "mm")
        d.text(x, y+112, f"{dx} × {dy} м", 18, MUTED, False, "mm")
    d.text(1185, 1274, "10 м", 18, INK)
    d.line([(1185, 1246), (1185+world["hu_per_m"]*10*scale, 1246)], INK, 3)


def render(layout, game, fonts, path):
    world = project(layout)
    graphs, active = index_build(game, world)
    d = Sheet(fonts)
    d.text(54, 62, "Сити-27", 50, INK, True)
    d.text(309, 68, "План мира и доступные маршруты", 31, MUTED)
    d.text(2100, 65, "RELOCATION     /     27", 23, INK, True, "rm")
    d.line([(54, 109), (2100, 109)], INK, 2)
    d.text(54, 155, f"План   ·   {len(layout['maps'])} районов", 29, INK, True)
    d.disc((59, 200), 5, MUTED)
    d.text(78, 200, f"{len(layout['transitions'])} мест перехода по плану", 20, MUTED)
    d.line([(512, 200), (558, 200)], LIVE, 6)
    d.text(573, 200, "Сеть навигации NPC в игре", 20, LIVE, True)
    d.line([(1145, 140), (1145, 1305)], RULE)
    d.text(1185, 155, f"В сборке   ·   {len(graphs)} карт", 29, INK, True)
    d.line([(1186, 200), (1233, 200)], LIVE, 3)
    d.text(1247, 200, "Пешком", 20, INK)
    d.track([(1443, 200), (1497, 200)])
    d.text(1511, 200, "Поезд и почтовая машина", 20, TRAIN)
    districts(d, layout, world, graphs)
    network(d, layout, world, graphs, active)
    d.line([(54, 1323), (2100, 1323)])
    d.text(54, 1351, "План из world_layout.json    /    Промежутки между ячейками не входят в районы.", 18, MUTED)
    d.text(1185, 1351, "Размах сети NPC в метрах. Двойная линия означает два отдельных входа.", 18, MUTED)
    d.save(path)
    print(len(graphs), "maps,", sum(len(n) for n, _ in graphs.values()), "nodes",
          len(active), "paired anchors:", *sorted(active))


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--game", type=Path, required=True)
    parser.add_argument("--out", type=Path, required=True)
    parser.add_argument("--font", type=Path, default=Path("C:/Windows/Fonts/arial.ttf"))
    parser.add_argument("--bold", type=Path, default=Path("C:/Windows/Fonts/arialbd.ttf"))
    args = parser.parse_args()
    render(json.loads((ROOT / "world_layout.json").read_text(encoding="utf-8-sig")),
           args.game, (args.font, args.bold), args.out)
