"""Small deterministic VMF writer for local renderer and level-transition fixtures."""
from itertools import count
from pathlib import Path


def xyz(vec):
    return " ".join(str(x) for x in vec)


def section(kind, data, children=()):
    lines = [kind, "{"]
    for key, value in data.items():
        if any(c in str(value) for c in '"\\\r\n'):
            raise ValueError(f"invalid VMF value for {key}")
        lines.append(f'\t"{key}" "{value}"')
    for child in children:
        lines.extend("\t" + line for line in child.splitlines())
    return "\n".join([*lines, "}"])


class Level:
    def __init__(self, sky="sky_day01_01"):
        self.ids = count(2)
        self.sky = sky
        self.mixed_lights = False
        self.solids = []
        self.entities = []

    def brush(self, lo, hi, material, lightmap=16):
        if not all(a < b for a, b in zip(lo, hi)):
            raise ValueError(f"empty brush {lo}..{hi}")
        x, y, z = lo
        a, b, c = hi
        # Source uses clockwise plane points as seen from the exterior.
        faces = (
            ((x, b, c), (a, b, c), (a, y, c)),
            ((x, y, z), (a, y, z), (a, b, z)),
            ((x, b, c), (x, y, c), (x, y, z)),
            ((a, b, z), (a, y, z), (a, y, c)),
            ((a, b, c), (x, b, c), (x, b, z)),
            ((a, y, z), (x, y, z), (x, y, c)),
        )
        sides = []
        for i, points in enumerate(faces):
            params = dict(
                id=next(self.ids),
                plane=" ".join("(" + xyz(point) + ")" for point in points),
                material=material if isinstance(material, str) else material[i],
                uaxis="[0 1 0 0] 0.25" if i in (2, 3) else "[1 0 0 0] 0.25",
                vaxis="[0 -1 0 0] 0.25" if i < 2 else "[0 0 -1 0] 0.25",
                rotation=0, lightmapscale=lightmap, smoothing_groups=0,
            )
            sides.append(section("side", params))
        return section("solid", dict(id=next(self.ids)), sides)

    def box(self, lo, hi, material, lightmap=16):
        self.solids.append(self.brush(lo, hi, material, lightmap))

    def entity(self, name, origin=None, *, children=(), **kwargs):
        keys = dict(id=next(self.ids), classname=name)
        if origin is not None:
            keys["origin"] = xyz(origin)
        self.entities.append(section("entity", {**keys, **kwargs}, children))

    def trigger(self, name, lo, hi, **kwargs):
        solid = self.brush(lo, hi, "tools/toolstrigger")
        self.entity(name, children=[solid], **kwargs)

    def courtyard(self, w, d, height, ground):
        sky = "tools/toolsskybox"
        self.box((-w-16, -d-16, -32), (w+16, d+16, 0), ground)
        self.box((-w-16, -d-16, height), (w+16, d+16, height+16), sky)
        self.box((-w-16, -d-16, 0), (-w, d+16, height), sky)
        self.box((w, -d-16, 0), (w+16, d+16, height), sky)
        self.box((-w, -d-16, 0), (w, -d, height), sky)
        self.box((-w, d, 0), (w, d+16, height), sky)
        self.entity("light_environment", (0, 0, height-64), angles="0 135 0", pitch=-48,
                    _light="248 223 186 500", _ambient="162 183 219 92",
                    _lightHDR="-1 -1 -1 1", _ambientHDR="-1 -1 -1 1",
                    _lightscaleHDR=1, _AmbientScaleHDR=1, SunSpreadAngle=3)

    def write(self, path, *, revision=1):
        path = Path(path)
        path.parent.mkdir(parents=True, exist_ok=True)
        header = section("versioninfo", dict(editorversion=400, editorbuild=10000,
                         mapversion=revision, formatversion=100, prefab=0))
        world = section("world", dict(id=1, classname="worldspawn", mapversion=revision,
                        skyname=self.sky, detailvbsp="detail.vbsp",
                        detailmaterial="detail/detailsprites",
                        **({"_meridian_hybrid": 1} if self.mixed_lights else {})), self.solids)
        path.write_text("\n".join([header, world, *self.entities, ""]), encoding="ascii")
