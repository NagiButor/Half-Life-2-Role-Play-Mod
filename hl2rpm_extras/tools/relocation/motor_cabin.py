"""Original City 27 cabin livery for the optional three-material APC.

Build a loose material overlay only. The input rig is local, is never copied,
and needs its own permission before distribution. An installed interior always
takes precedence. The existing body and glass come from the mounted game.
"""
from __future__ import annotations

import argparse
import math
from pathlib import Path
import struct
import sys
import tempfile

import numpy as np
from PIL import Image, ImageDraw

TARGET = "materials/models/combine_apc/apc01interior"
VMT = '''"VertexLitGeneric"
{
    "$basetexture" "models/combine_apc/apc01interior"
    "$surfaceprop" "metal"
    "$envmap" "env_cubemap"
    "$basealphaenvmapmask" "1"
    "$envmaptint" "[0.14 0.18 0.21]"
}
'''


def fits(data):
    """Read the v48 texture and search path tables, without loading an MDL."""
    if len(data) < 220 or data[:4] != b"IDST" or struct.unpack_from("<I", data, 4)[0] != 48:
        return False

    def string(pos):
        if not 0 < pos < len(data):
            return b""
        end = data.find(b"\0", pos, min(pos+256, len(data)))
        return data[pos:end].lower().replace(b"\\", b"/") if end > pos else b""

    n, first, count, paths = struct.unpack_from("<4I", data, 204)
    if n != 3 or count != 1 or first+64*n > len(data) or paths+4 > len(data):
        return False
    names = [string(p + struct.unpack_from("<I", data, p)[0])
             for p in range(first, first+64*n, 64)]
    return (names == [b"glass", b"apc01interior", b"apc01blue"]
            and string(struct.unpack_from("<I", data, paths)[0]) == b"models/combine_apc/")


def paint():
    # Chart measurements in 512ths. Shared handed parts cannot carry text.
    scale = 3
    size = 512*scale
    rng = np.random.default_rng(27042)
    steel, edge, seam = (74, 84, 91, 120), (117, 126, 128, 184), (22, 29, 33, 65)
    lip, blue, rubber = (47, 57, 66, 97), (52, 69, 83, 110), (35, 40, 42, 26)
    brass, signal = (194, 124, 47, 155), (123, 187, 191, 168)
    image = Image.new("RGBA", (size, size), steel)
    draw = ImageDraw.Draw(image)

    def pts(seq):
        return tuple(round(v*scale) for v in seq)

    def line(seq, col, thick=1):
        draw.line(pts(seq), col, width=max(1, round(thick*scale)))

    def frame(x, y, u, v, col, radius=1.5, inset=True):
        for dy, color, extra in ((1, edge if inset else seam, 1), (0, seam, .7), (0, col, 0)):
            draw.rounded_rectangle(pts((x-extra, y-extra+dy, u+extra, v+extra+dy)),
                                   round((radius+extra)*scale), fill=color)

    def pin(x, y, r=1.8):
        draw.ellipse(pts((x-r, y-r+.6, x+r, y+r+.6)), fill=edge)
        draw.ellipse(pts((x-r, y-r, x+r, y+r)), fill=seam)
        draw.ellipse(pts((x-.65*r, y-.65*r, x+.65*r, y+.65*r)), fill=steel)
        line((x-r*.4, y+.2, x+r*.4, y-.2), seam, .4)

    def heat_sink(x, y, w, rows, gap=4):
        frame(x, y, x+w, y+gap*(rows+1), lip, 2)
        for k in range(1, rows+1):
            v = y+k*gap
            line((x+3, v+.95, x+w-3, v+.95), steel, gap*.38)
            line((x+3, v, x+w-3, v), seam, gap*.48)

    def gauge(x, y, r, aim):
        for i, col in enumerate((edge, seam, steel, rubber)):
            a = r - i*1.05
            draw.ellipse(pts((x-a, y-a, x+a, y+a)), fill=col)
        for k in range(31):
            a = (46+k*8.8)*math.pi/180
            rx, ry = math.cos(a), math.sin(a)
            b, c = r-5, r-(10 if k % 5 == 0 else 7)
            line((x+c*rx, y+c*ry, x+b*rx, y+b*ry), signal if k < 26 else brass, .9)
        line((x, y, x+math.cos(aim)*(r-6), y+math.sin(aim)*(r-6)), brass, 1.15)
        pin(x, y, 2.4)

    # Welded tub below the slit and the latch on its inner lip.
    frame(182, -6, 305, 184, blue, 6)
    frame(212, 31, 299, 116, lip, 8)
    frame(221, 39, 291, 80, blue, 3)
    for x in (226, 286):
        for y in (45, 74):
            pin(x, y)
    heat_sink(228, 86, 56, 5, 4)
    for x in (198, 309):
        line((x, 38, x-8, 156), seam, 2)
        line((x+2, 38, x-6, 156), edge, 1)
    for y in (13, 21):
        line((212, y, 299, y), steel, 1)
    # Roof rail, folding door panel, a handhold and a plain latch plate.
    frame(374, 1, 493, 123, blue, 6)
    frame(386, 39, 456, 109, lip, 6)
    frame(392, 46, 450, 101, steel, 5)
    frame(397, 58, 442, 78, seam, 5)
    frame(398, 56, 441, 64, edge, 2, False)
    pin(401, 60)
    pin(437, 60)
    for x in (400, 416, 432):
        line((x, 85, x+10, 85), brass, 2)
    for x in (382, 461):
        for y in (38, 107):
            pin(x, y)
    frame(181, 131, 366, 149, rubber, 1)
    line((182, 139, 366, 139), lip, 1.6)

    # Service panel behind the seat and a corrugated nonslip footwell.
    frame(391, 141, 516, 278, blue, 4)
    for x in (403, 496):
        frame(x, 165, x+6, 255, steel)
        for y in (171, 211, 249):
            pin(x+3, y)
    heat_sink(418, 170, 69, 8)
    frame(418, 220, 487, 252, lip, 2)
    for x in range(395, 516, 6):
        line((x, 323, x, 408), lip, 3)
        line((x+1, 323, x+1, 408), seam, 1)
    for x in (401, 418, 486, 503):
        for y in (271, 312, 399):
            pin(x, y)
    frame(393, 276, 512, 304, rubber, 3)

    # Worn upholstered pads. Double piping follows the taper of the backrest.
    frame(193, 226, 372, 508, rubber, 20)
    for s in (-1, 1):
        for dx, col, thickness in ((0, seam, 5), (1.3, lip, 1), (3.5, steel, .6)):
            line(tuple(a for x,y in ((19, 255), (36, 296), (45, 342), (48, 381),
                                      (47, 419), (48, 460), (67, 495))
                       for a in (282+s*(x-dx), y)), col, thickness)
    for y,w in ((273,22),(284,26),(299,30),(315,32),(331,36),(347,38),(363,39),
                (396,40),(413,40),(428,40),(445,40),(459,40)):
        line((282-w, y, 282+w, y), seam, 2)
        line((282-w, y+1, 282+w, y+1), lip, 1)
    for y in (368, 375, 470):
        for x in range(244, 324, 4):
            line((x, y, x+2, y), steel, .55)

    # Steering grips, hinge, two fasteners, brake pedal and armature.
    frame(-5, 33, 78, 201, rubber, 2)
    for x in (8, 64):
        line((x, 41, x, 195), lip, 1.5)
        for y in range(42, 193, 5):
            line((x, y, x+3, y+1), steel, .5)
    frame(131, 309, 192, 375, lip, 5)
    frame(79, 34, 172, 234, blue, 2)
    for y in (47, 221):
        for x in (105, 149):
            pin(x, y)
    gauge(126, 96, 29, 2.73)
    gauge(126, 171, 29, 5.12)
    for y in (71, 78, 85, 92, 99, 106, 113, 120, 127, 134):
        line((88, y, 94, y), signal if y > 92 else lip, 2.8)
    for y in (148, 159, 170, 181, 192):
        frame(87, y, 94, y+5, brass if y == 159 else rubber, .65)
    frame(63, 235, 175, 294, lip, 4)
    heat_sink(79, 245, 80, 7)
    for x in (71, 167):
        for y in (251, 279):
            pin(x, y)
    for x in (182, 196):
        pin(x, 199, 5)
    for x in (107, 116, 123):
        line((x, 317, x, 512), lip, 3)
    frame(427, 411, 506, 506, rubber, 4)
    for y in range(419, 498, 7):
        line((436, y, 498, y), seam, 3)
        line((436, y+1, 498, y+1), lip, 1)

    # Multi-scale variation is restrained so it survives mipmapping.
    for _ in range(405):
        x, y = rng.uniform(0, 512, 2)
        if 195 <= x < 373 and 225 <= y:
            continue
        line((x, y, x+rng.normal(0, 2), y+rng.normal(0, 1.5)), edge, .32)
    samples = np.asarray(image).astype(np.float32)
    for n, strength in ((11, 4.8), (52, 3.3), (206, 2.0), (size, 3.6)):
        field = Image.fromarray(rng.normal(0, strength, (n, n)).astype(np.float32))
        samples[:, :, :3] += np.asarray(field.resize(image.size, Image.Resampling.BICUBIC))[:, :, None]
    return np.asarray(Image.fromarray(np.uint8(samples.clip(0, 255))).resize(
        (1024, 1024), Image.Resampling.LANCZOS))


def build(model, out):
    if not fits(model.read_bytes()):
        raise ValueError(f"Unsupported cabin layout in {model}")
    vmt, vtf = (out / (TARGET+ext) for ext in (".vmt", ".vtf"))
    for game in (model.parent.parent, out):
        for ext in (".vmt", ".vtf"):
            if (game / (TARGET+ext)).exists():
                raise FileExistsError(game / (TARGET+ext))
    tools = str(Path(__file__).resolve().parents[1])
    if tools not in sys.path:
        sys.path.insert(0, tools)
    import hd_textures
    with tempfile.TemporaryDirectory() as temp:
        staged = Path(temp) / vtf.name
        hd_textures.write_vtf(str(staged), paint(), 0x10, True)
        vtf.parent.mkdir(parents=True, exist_ok=True)
        with vtf.open("xb") as f:
            f.write(staged.read_bytes())
        with vmt.open("x", encoding="ascii", newline="\n") as f:
            f.write(VMT)
    return vmt, vtf


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("model", type=Path)
    parser.add_argument("out", type=Path)
    args = parser.parse_args()
    print(*build(args.model, args.out), sep="\n")
