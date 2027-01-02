"""The West Station validator.

The punch and both rollers run on an inclined bed. Distances are in Hammer
units from the deck datum. The paper is a single selectable body group.
An issue and an amendment have different contact events, but travel the
same distance. Closing a dialogue cannot advance the counterfoil.
"""
from __future__ import annotations

import json
from math import sin, cos, atan
from pathlib import Path
import struct
import subprocess

from foundry import AUTHOR, PARTS, author_cmd

NAME = "file_press"
MODEL = "models/city27/"+NAME
FORMS = ("open", "issued", "amended")
CARDS = tuple("entry_"+s for s in FORMS)
FILES = [MODEL+ext for ext in PARTS] + ["materials/"+MODEL+ext for ext in
                                      (".vmt", ".vtf", "_normal.vtf")]
FILES += ["materials/models/city27/"+card+ext for card in CARDS for ext in (".vmt", ".vtf")]
FPS, FRAMES, CONTACT = 30, 36, 15
SLOPE = atan(.235)
RISE, RUN = sin(SLOPE), cos(SLOPE)
FEED, RADIUS = 11.2, .91
AXLE = (0., 2.92, 1.056)
LIFT = 1.58


def bed(x, run, height):
    return x, RUN*run - RISE*height, 3.24 + RISE*run + RUN*height


BONES = (("casting", -1, (0,0,0)), ("file", 0, bed(0, 0, .11)),
         ("punch", 0, bed(3., 7.86, LIFT)), ("axle", 0, bed(*AXLE)))


def phase(f, start, stop):
    u = min(1., max(0., (f-start)/(stop-start)))
    return u*u*(3-2*u)


def pose(frame):
    feed = FEED * (phase(frame, 1, 12)-phase(frame, 21, 34))
    drop = LIFT * (phase(frame, 12, CONTACT)-phase(frame, 17, 21))
    # Bottom of the drive tyre follows the card. Use an unwrapped angle
    # so the frame-to-frame motion remains unambiguous across a full turn.
    return (((0, 0, 0), 0.), (bed(0, feed, .11), 0.),
            (bed(3., 7.86, LIFT-drop), 0.), (bed(*AXLE), feed/RADIUS))


def skeleton(frames):
    lines = ["version 1", "nodes"]
    lines.extend(f'{i} "{name}" {parent}' for i, (name, parent, _) in enumerate(BONES))
    lines.extend(("end", "skeleton"))
    for n, frame in enumerate(frames):
        lines.append(f"time {n}")
        for i, ((x, y, z), a) in enumerate(pose(frame)):
            lines.append(f"{i} {x:.6f} {y:.6f} {z:.6f} {a:.8f} 0 0")
    return "\n".join(lines+["end",""])


def studio_text():
    # A map input carrying the body value is emitted by the prop itself
    # when the jaw lands. Event 1100 can only carry an input name.
    lines = [f'$modelname "city27/{NAME}.mdl"', '$origin 0 0 0 -90',
             '$body "frame" "press.smd"', '$bodygroup "counterfoil"', '{', '    blank']
    lines.extend(f'    studio "{key}.smd"' for key in CARDS)
    lines.extend(['}', '$cdmaterials "models/city27"', '$surfaceprop "metal"',
                  '$sequence "idle" "rest.smd" fps 1'])
    for index, state in enumerate(FORMS[1:], 1):
        lines.extend([f'$sequence "{state}" "feed.smd" {{',
                      f'    fps {FPS} fadein 0 fadeout 0',
                      '    { event 1004 1 "Buttons.snd34" }',
                      f'    {{ event 1100 {CONTACT} "FireUser{index}" }}',
                      f'    {{ event 1004 {CONTACT} "DoorHandles.Locked1" }}',
                      '}'])
    for i, dist in enumerate((172, 410), 1):
        lines.extend([f'$lod {dist}', '{', f'    replacemodel "press.smd" "press_{i}.smd"', '}'])
    return "\n".join(lines+[""])


# A single atlas covers all rigid parts. The upper left is the stove finish,
# the strip to its right is the ink pad, lacquered nickel, brass and rubber.
COLOUR = {
    "body": (55, 87, 77), "gloss": (35, 59, 54), "pad": (86, 34, 37),
    "nickel": (155, 151, 134), "brass": (182, 145, 85),
    "tyre": (32, 31, 29), "serial": (35, 39, 38), "witness": (173, 86, 55)
}
PATCH = {
    "body": (8, 8, 321, 311), "gloss": (8, 327, 321, 400),
    "pad": (338, 9, 502, 76), "nickel": (338, 94, 502, 216),
    "brass": (338, 234, 502, 325), "tyre": (338, 344, 502, 425),
    "serial": (8, 416, 321, 503), "witness": (338, 441, 502, 503)
}


def uv(key, u, v):
    if key in CARDS:
        return (.002 + .996*u, .004 + .992*v)
    a, b, r, t = PATCH[key]
    return ((a+(r-a)*u)/512, (b+(t-b)*v)/512)


def finish():
    import numpy as np
    from PIL import Image, ImageDraw
    from signshop import inscription
    rng = np.random.default_rng(270617)
    y, x = np.mgrid[:512, :512].astype("float32")

    def grain(n):
        field = rng.normal(0, 1, (n, n)).astype("float32")
        return np.array(Image.fromarray(field).resize((512, 512), Image.Resampling.BICUBIC))

    speck, fleck, dirt, broad = map(grain, (512, 223, 49, 9))
    rgb = np.full((512, 512, 3), COLOUR["body"], np.float32)
    rough, height = np.full_like(x, .25), np.zeros_like(x)
    for key, (a, b, r, t) in PATCH.items():
        sel = np.s_[b-7:t+8, a-7:r+8]
        rgb[sel] = COLOUR[key]
        if key in ("body", "gloss"):
            d = np.minimum(np.minimum(x-a, r-x), np.minimum(y-b, t-y))
            exposed = np.clip((3.3-d)*.7 + .61*dirt+.38*fleck+.6*broad, 0., 1.)
            exposed += .8*(dirt+fleck*1.3+speck*.4>4.8)
            # Old baked paint with bare steel concentrated on handled edges.
            rgb[sel] += exposed[sel][..., None]*[84, 37, 20]
            rough[sel] = .34 + .21*exposed[sel]
            height[sel] = .105*fleck[sel]-.63*exposed[sel]
        elif key in ("nickel", "brass"):
            rough[sel] = (.68+.07*fleck+.078*dirt)[sel]
            rgb[sel] *= (1+.026*np.sin(x*.13+y*2.44)+.067*dirt)[sel][..., None]
            height[sel] = .032*speck[sel]
        elif key == "tyre":
            rough[sel] = .09
            height[sel] = .12*speck[sel]
    paint = Image.fromarray(rgb.clip(0, 255).astype(np.uint8))
    border = ImageDraw.Draw(paint)
    cream = (206, 187, 136)
    border.rounded_rectangle(PATCH["serial"], 8, outline=(168, 139, 88), width=5)
    inscription(paint, (29, 429, 298, 453), "WEST   DEPOT", cream, "courbd.ttf")
    inscription(paint, (59, 463, 265, 492), "II    0463", cream, "consolab.ttf")
    for u in (31, 299):
        border.ellipse((u-7, 468, u+7, 482), fill=cream)
        border.line((u-5, 470, u+5, 480), fill=(44, 42, 35), width=3)
    colour = np.asarray(paint)*(1.+(.055*speck+.035*fleck+.05*dirt+.046*broad)[..., None])
    dy, dx = np.gradient(height)
    normals = np.stack((-dx, dy, np.ones_like(dx)), axis=2)
    normals /= np.linalg.norm(normals, axis=2, keepdims=True)
    base, normal = (np.full((512, 512, 4), 255, np.uint8) for _ in range(2))
    base[:, :, :3] = np.clip(colour, 0, 255)
    normal[:, :, :3] = 127.5*(normals+1)
    normal[:, :, 3] = np.clip(255*rough, 0, 255)
    return base, normal


def materials(game):
    import numpy as np
    from signshop import write_vtf, entry_card
    parent = (game/"materials"/MODEL).parent
    parent.mkdir(parents=True, exist_ok=True)
    for card, status in zip(CARDS, ("", "ISSUED", "AMENDED"), strict=True):
        paper = np.array(entry_card(status).convert("RGBA"))
        write_vtf(str(parent/(card+".vtf")), paper, 0x10, False)
        (parent/(card+".vmt")).write_text(
            '"VertexLitGeneric"\n{\n'
            f'    "$basetexture" "models/city27/{card}"\n'
            '    "$surfaceprop" "paper"\n}\n', encoding="ascii", newline="\n")
    base, normal = finish()
    write_vtf(str(parent/(NAME+".vtf")), base, 0x10, False)
    write_vtf(str(parent/(NAME+"_normal.vtf")), normal, 0x80, True)
    (parent/(NAME+".vmt")).write_text(
        '"VertexLitGeneric"\n{\n'
        f'    "$basetexture" "{MODEL}"\n    "$bumpmap" "{MODEL}_normal"\n'
        '    "$phong" "1"\n    "$phongexponent" "21"\n    "$phongboost" "0.84"\n'
        '    "$phongfresnelranges" "[.18 .50 .73]"\n    "$surfaceprop" "metal"\n}\n',
        encoding="ascii", newline="\n")


def validate(game):
    checks = set()
    for ext, offset in zip(PARTS, (8, 8, 16), strict=True):
        data = (game/(MODEL+ext)).read_bytes()
        checks.add(struct.unpack_from("<I", data, offset)[0])
        if ext == ".vvd":
            n, a, b, c = struct.unpack_from("<4i", data, 12)
            if not (n == 3 and a > b > c > 0):
                raise ValueError("Validator needs three LODs")
        elif ext == ".mdl":
            keys = ["idle", "counterfoil", "FireUser1", "FireUser2", *FORMS[1:],
                    "Buttons.snd34", "DoorHandles.Locked1", *CARDS]
            for key in keys:
                if key.encode()+b"\0" not in data:
                    raise ValueError(f"Missing {key} in {MODEL}")
    if len(checks) != 1:
        raise ValueError("Validator MDL/VVD/VTX mismatch")


def build(work, game, bindir, env):
    work.mkdir(parents=True, exist_ok=True)
    (game/MODEL).parent.mkdir(parents=True, exist_ok=True)
    cmd = author_cmd(work, [])
    cmd[cmd.index(str(AUTHOR))] = str(Path(__file__).with_name("press_work.py").resolve())
    log = work/"blender.log"
    with log.open("wb") as dst:
        ret = subprocess.run(cmd, env=env, stdout=dst, stderr=subprocess.STDOUT)
    if ret.returncode:
        raise RuntimeError(log.read_text(errors="replace")[-1540:])
    counts = json.loads((work/"cutlist.json").read_bytes())
    if not counts["press"] > counts["press_1"] > counts["press_2"] > 0:
        raise ValueError(f"Bad validator LOD {counts}")
    print(NAME, counts, "triangles", flush=True)
    materials(game)
    for tag, frames in (("rest", [0]), ("feed", range(FRAMES+1))):
        (work/(tag+".smd")).write_text(skeleton(frames), encoding="ascii", newline="\n")
    qc = work/(NAME+".qc")
    qc.write_text(studio_text(), encoding="ascii", newline="\n")
    log = work/"studio.log"
    with log.open("wb") as dst:
        cmd = [str(bindir/"studiomdl.exe"), "-game", str(game), "-nop4", str(qc.resolve())]
        ret = subprocess.run(cmd, env=env, cwd=work, stdout=dst, stderr=subprocess.STDOUT)
    text = log.read_text(errors="replace")
    if ret.returncode or "ERROR" in text or "WARNING" in text:
        raise RuntimeError(text[-1576:])
    validate(game)
