"""Paintwork for car 412. One sheet for the shell, lettering and interior."""
from __future__ import annotations

import numpy as np
from PIL import Image, ImageDraw

from signshop import inscription


# Do not include the bleed area in the UV transform. The car rails are
# often only a few pixels high in the square.
SIZE = 1024
BORDER = 6
RECT = {
    "side": (0, 0, 512, 192), "red": (512, 0, 1024, 192),
    "ivory": (0, 192, 512, 352), "oak": (512, 192, 1024, 352),
    "roof": (0, 352, 512, 512), "iron": (512, 352, 768, 512),
    "steel": (768, 352, 1024, 512),
    "out": (0, 512, 512, 640), "in": (512, 512, 1024, 640),
    "number": (0, 640, 256, 768), "head": (256, 640, 384, 768),
    "tail": (384, 640, 512, 768), "vent": (512, 640, 768, 768),
    "bench": (768, 640, 1024, 768), "black": (0, 768, 128, 896),
    "pole": (128, 768, 256, 896), "trim": (256, 768, 384, 896),
    "lamp": (384, 768, 512, 896), "fare": (512, 768, 1024, 896),
    "step": (0, 896, 256, 1024), "plate": (256, 896, 512, 1024),
    "floor": (512, 896, 1024, 1024),
}
RED = (135, 46, 32)
SHELL = (199, 181, 137)
CARBON = (45, 45, 39)
PAINT = {
    "side": RED, "red": RED, "ivory": SHELL, "oak": (126, 78, 45),
    "roof": (134, 135, 121), "iron": (62, 58, 53), "steel": (111, 112, 103),
    "out": (31, 33, 30), "in": (31, 33, 30), "number": RED,
    "head": (198, 189, 162), "tail": (155, 43, 23), "vent": (85, 79, 62),
    "bench": (91, 80, 57), "black": (35, 34, 32), "pole": (181, 129, 49),
    "trim": (211, 191, 129), "lamp": (199, 185, 142), "fare": (193, 185, 146),
    "step": (88, 86, 75), "plate": (43, 54, 51), "floor": (87, 69, 52),
}


def labels(img, key):
    d = ImageDraw.Draw(img)
    w, h = img.size
    if key == "side":
        d.line((0, 13, w, 13), fill=(194, 164, 95), width=5)
        d.line((0, 19, w, 19), fill=(201, 164, 93), width=2)
        for i in (9, w-11):
            d.line((i, 0, i, h), (83, 42, 31), width=2)
            d.line((i+2, 0, i+2, h), (178, 69, 39))
            for y in (32, 93, h-16):
                d.ellipse((i+2, y-3, i+7, y+3), fill=(75, 42, 28))
                d.ellipse((i+2, y-3, i+6, y), fill=(192, 89, 64))
    elif key in ("out", "in"):
        d.rectangle((8, 9, 116, h-10), fill=(209, 196, 157))
        inscription(img, (32, 16, 92, h-17), "6", CARBON)
        inscription(img, (138, 26, w-16, h-26),
                    "CANAL 9" if key == "out" else "WEST STN.", (216, 204, 164), gap=6)
    elif key == "number":
        inscription(img, (25, 17, w-25, h-17), "412", (212, 186, 126), gap=12, style="SemiBold")
    elif key in ("head", "tail", "lamp"):
        for x in range(3, w, 6):
            d.line((x, 0, x, h), tuple(int(k*.7) for k in PAINT[key]), width=1)
        for y in range(9, h, 21):
            d.line((0, y, w, y), tuple(int(k*.71) for k in PAINT[key]))
        if key != "lamp":
            d.ellipse((7, 7, w-8, h-8), outline=(121, 113, 95), width=4)
            d.arc((13, 11, w-14, h-11), 204, 305, fill=(233, 219, 190), width=6)
    elif key == "fare":
        d.line((13, 57, w-14, 57), fill=(53, 60, 55), width=3)
        inscription(img, (21, 12, w-21, 48), "WEST     -     MARKET     -     CANAL 9", CARBON)
        inscription(img, (95, 69, w-94, h-10), "KEEP TICKET", CARBON, gap=8)
    elif key == "plate":
        d.rounded_rectangle((4, 4, w-4, h-4), 5, outline=SHELL, width=2)
        inscription(img, (20, 15, w-20, 54), "BRAKE", SHELL, gap=22)
        inscription(img, (20, 66, w-20, h-15), "O  -  I  -  II  -  III", SHELL)
    elif key == "vent":
        for y in range(10, h-5, 11):
            d.rectangle((9, y, w-8, y+7), fill=(40, 38, 33))
            d.line((9, y, w-8, y), fill=(152, 150, 125), width=2)
        for x in (w//3, 2*w//3):
            d.rectangle((x-2, 4, x+2, h-4), fill=(109, 105, 88))
    elif key == "floor":
        for y in range(0, h, 15):
            d.line((0, y, w, y), fill=(47, 42, 37), width=2)
            d.line((0, y+2, w, y+2), fill=(116, 94, 69))
    elif key == "step":
        for y in range(3, h+10, 11):
            for x in range((y//11 % 2)*7, w+7, 16):
                d.line((x-5, y+4, x+5, y-4), fill=(45, 42, 39), width=3)
                d.line((x-4, y+3, x+4, y-4), fill=(126, 118, 105), width=2)
    elif key == "roof":
        for x in range(60, w, 125):
            d.line((x, 0, x, h), fill=(87, 89, 84), width=3)
            d.line((x+2, 0, x+2, h), fill=(159, 157, 130), width=2)
    return img


def sheet():
    pixels = np.full((SIZE, SIZE, 4), 255, np.uint8)
    for i, (key, (x0, y0, x1, y1)) in enumerate(RECT.items()):
        w, h = x1-x0-2*BORDER, y1-y0-2*BORDER
        img = labels(Image.new("RGB", (w, h), PAINT[key]), key)
        rng = np.random.default_rng(41200+i)

        def field(a, b):
            tile = rng.normal(128, 25, (b, a)).clip(0, 255).astype(np.uint8)
            return (np.asarray(Image.fromarray(tile).resize((w, h), Image.Resampling.BICUBIC),
                               dtype=np.float32)-128)/25

        y, x = np.mgrid[:h, :w]
        grit = field(w, h)
        patches = field(w//13, h//8)
        rain = field(w//4, 3)
        tone = .055*grit + .056*patches + .065*rain + .051*field(5, 3)
        edge = np.minimum(np.minimum(x, w-1-x), np.minimum(y, h-y-1))
        worn = (key in ("side", "red", "roof", "ivory", "vent", "pole", "steel", "number"))
        if key in ("oak", "floor"):
            tone += .084*field(6, h)+.041*np.sin(y*.56+x*.09+patches)
        if key == "side":
            tone -= (y/h)**4*.25
        if key in ("out", "in", "fare", "plate"):
            tone *= .51
        col = np.asarray(img, dtype=np.float32)*(1+tone[:, :, None])
        if worn:
            wear = patches*.81+grit*.28+field(w//3, h//3)*.38+.29*rain
            thresh = 2.8-1.8*np.maximum(0, 1-edge/12)-.42*y/h
            rust = np.array([78, 48, 31]) + grit[:, :, None]*13
            col = np.where((wear > thresh-.2)[:, :, None], col*.48, col)
            col = np.where((wear > thresh)[:, :, None], rust, col)
        tile = np.pad(col.clip(0, 255).astype(np.uint8),
                      ((BORDER, BORDER), (BORDER, BORDER), (0, 0)), "edge")
        pixels[y0:y1, x0:x1, :3] = tile
    return pixels
