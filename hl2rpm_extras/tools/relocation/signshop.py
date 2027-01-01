"""Paint the railway's missing wayfinding plates and export stock-compatible materials.

Run with a separate staging game, e.g. python signshop.py --game E:/Build/hl2rpm.
Glyphs are rasterised at build time. No font files are redistributed.
"""
from __future__ import annotations

import argparse
from pathlib import Path
import sys
import zlib

import numpy as np
from PIL import Image, ImageDraw, ImageFont

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
from hd_textures import write_vtf


BLUE = (38, 63, 72)
CREAM = (218, 213, 187)
OCHRE = (220, 161, 65)
CHARCOAL = (34, 35, 33)
RED = (128, 54, 40)
SERIES = "city27/rail"
TYPE = "bahnschrift.ttf"


def inscription(image, frame, value, ink=CREAM, family=TYPE, gap=0, style="Bold"):
    """Fit the painted letterform rather than its nominal font metrics."""
    font = ImageFont.truetype(family, 216)
    if family == TYPE:
        font.set_variation_by_name(style)
    advances = [int(font.getlength(c)+gap) for c in value]
    src = Image.new("L", (sum(advances)+80, 340))
    p = ImageDraw.Draw(src)
    x = 35
    for char, advance in zip(value, advances):
        p.text((x, 20), char, font=font, fill=255)
        x += advance
    left, top, right, bottom = frame
    mask = src.crop(src.getbbox()).resize((right-left, bottom-top), Image.Resampling.LANCZOS)
    image.paste(ink, frame, mask)


def aging(image, seed):
    """Small chips around fasteners, enamel blooms and rain deposits."""
    rng = np.random.default_rng(zlib.crc32(seed.encode()))
    w, h = image.size
    def field(dx, dy):
        table = rng.normal(128, 27, (dy, dx)).clip(0, 255).astype(np.uint8)
        a = Image.fromarray(table).resize((w, h), Image.Resampling.BICUBIC)
        return (np.asarray(a).astype(float)-128)/27.0
    y, x = np.ogrid[0:h, 0:w]
    dist = np.minimum(np.minimum(x, w-1-x), np.minimum(y, h-1-y))
    grit = field(w, h)
    streak = field(w//9, 3)
    stain = field(w//56, 5)
    img = np.asarray(image, dtype=np.float32)
    falloff = np.maximum(1.0-dist/12, 0)
    scuff = (grit+stain*.6+field(w//2, h//3)*.64) > 4.25-3.0*falloff
    rust = np.array([88, 63, 42]) + grit[..., None]*10
    img = (img*(1.0 + (.048*streak+.05*stain+.026*grit-.29*falloff)[..., None])
           + (2.5*grit+2*streak)[..., None])
    return Image.fromarray(np.where(scuff[..., None], rust, img).clip(0, 255).astype(np.uint8))


def plate(w, h, col=BLUE, line=CREAM):
    img = Image.new("RGB", (w, h), col)
    g = ImageDraw.Draw(img)
    edge = max(6, int(h/19))
    if line:
        g.rounded_rectangle((edge, edge, w-1-edge, h-1-edge),
                            radius=edge, outline=line, width=max(2, edge//4))
    # Countersunk heads have a thin highlight opposite the seat.
    for x in (2*edge, w-1-2*edge):
        for y in (2*edge, h-1-2*edge):
            g.ellipse((x-4, y-4, x+5, y+5), (21, 26, 28))
            g.ellipse((x-4, y-4, x+3, y+3), (115, 110, 92))
            g.line((x-2, y-2, x+1, y+1), fill=(58, 56, 45), width=2)
    return img


def arrow(img, at, direction, color):
    x, y = at
    s = min(img.height/128, 1.7)
    coords = [(-21, -5), (4, -5), (-6, -15), (1, -22),
              (23, 0), (1, 22), (-6, 15), (4, 5), (-21, 5)]
    def rotate(i, j):
        for _ in range({"right": 0, "down": 1, "left": 2, "up": 3}[direction]):
            i, j = -j, i
        return x+s*i, y+s*j
    ImageDraw.Draw(img).polygon([rotate(*xy) for xy in coords], fill=color)


def title():
    """Surviving pre-war name board. The transfer office uses its own signs."""
    ink = (219, 214, 192)
    img = plate(1024, 256, (37, 51, 52), ink)
    inscription(img, (92, 58, 932, 199), "WEST STATION", ink, gap=30, style="SemiBold")
    return img


def pointer(text, direction=None, dark=False):
    bg, fg = (CREAM, CHARCOAL) if dark else (BLUE, CREAM)
    img = plate(512, 128, bg, fg)
    if direction:
        arrow(img, (61, 64), direction, RED if dark else OCHRE)
    left = 110 if direction else 45
    width = 472-left
    tw = min(width, int((len(text)+.2)*53))
    left += (width-tw)//2
    inscription(img, (left, 32, left+tw, 96), text, fg, gap=14)
    return img


def number(n):
    img = plate(256, 256)
    inscription(img, (64, 41, 192, 215), str(n), gap=5)
    return img


def weighbill():
    """Graduations for the clock scale and the retained rail copy."""
    from math import cos, radians, sin
    ink, vellum, carbon = (44, 46, 39), (205, 196, 163), (54, 73, 90)
    img = Image.new("RGB", (1024, 512), (213, 206, 181))
    d = ImageDraw.Draw(img)
    for r, w in ((243, 6), (231, 2), (190, 2)):
        d.ellipse((256-r, 256-r, 256+r, 256+r), outline=ink, width=w)

    def hand(k, reach):
        a = radians(-138 + k*2.76)
        return round(256+reach*sin(a)), round(256-reach*cos(a))
    for i in range(101):
        length = 188 if i % 5 == 0 else 206
        d.line([hand(i, 225), hand(i, length)], ink, 5 if i % 5 == 0 else 3)
        if i % 10 == 0:
            x, y = hand(i, 154)
            w = 12*len(str(i))
            inscription(img, (x-w, y-16, x+w, y+16), str(i), ink, "consolab.ttf")
    inscription(img, (230, 153, 282, 184), "kg", ink)
    inscription(img, (185, 325, 327, 344), "100 x 1 kg", ink, gap=10)
    inscription(img, (222, 436, 290, 448), "No. 0846", carbon)
    d.polygon([hand(0, 218), (276, 251), (303, 205), (304, 228), (262, 277)], fill=RED)
    d.ellipse((230, 230, 282, 282), fill=ink)
    d.ellipse((242, 242, 270, 270), fill=OCHRE)
    # Counterfoil over the case lid, in the margin beyond the round
    # dial. Keep both the heading and the coloured routing band legible.
    d.rectangle((9, 6, 90, 65), fill=vellum)
    d.rectangle((16, 7, 83, 65), outline=carbon, width=1)
    d.rectangle((18, 16, 81, 42), fill=carbon)
    inscription(img, (23, 21, 77, 38), "WEST", vellum, gap=12)
    d.line((20, 51, 36, 51), RED, 3)
    d.line((64, 51, 79, 51), RED, 3)
    inscription(img, (42, 45, 58, 57), "27", ink, "consolab.ttf")
    # The check number and time must also be legible in an oblique
    # view at the normal use distance. No floating text over the scale.
    d.rectangle((512, 0, 1023, 511), fill=vellum)
    d.rectangle((574, 37, 962, 470), outline=carbon, width=3)
    d.rectangle((578, 68, 958, 116), fill=carbon)
    inscription(img, (616, 80, 920, 104), "WEST    /    LUGGAGE", vellum, gap=5)
    inscription(img, (593, 145, 938, 216), "W-081", ink, "consolab.ttf", gap=9)
    d.line((575, 235, 960, 235), carbon, 3)
    inscription(img, (599, 249, 726, 286), "05.40", carbon, "consolab.ttf")
    inscription(img, (812, 249, 934, 286), "9 kg", carbon, "consolab.ttf")
    d.rectangle((597, 304, 936, 380), outline=RED, width=6)
    inscription(img, (612, 323, 921, 362), "UNCLAIMED", RED, gap=3)
    inscription(img, (597, 420, 724, 443), "SIGNED", carbon)
    inscription(img, (765, 405, 934, 447), "HAVAS", ink, "consolab.ttf")
    for y in range(53, 485, 24):
        d.ellipse((561, y, 566, y+5), fill=(129, 113, 90))
    return aging(img, "east-copy")


def cargo_sheet():
    """The gross and tare on the road copy disagree with the scale."""
    ink = (35, 46, 50)
    paper = (205, 199, 167)
    img = Image.new("RGB", (512, 512), paper)
    d = ImageDraw.Draw(img)
    d.rectangle((9, 10, 502, 502), outline=ink, width=5)
    d.rectangle((17, 19, 494, 127), fill=ink)
    inscription(img, (46, 49, 298, 101), "LOAD", paper, gap=21)
    inscription(img, (350, 37, 458, 107), "41", OCHRE)
    for i, (field, value) in enumerate((("TARE", "3200"), ("GROSS", "4200"), ("NET", "1000"))):
        y = 157+i*97
        col = RED if i == 2 else ink
        inscription(img, (44, y+12, 44+30*len(field), y+49), field, col, gap=4)
        inscription(img, (248, y, 409, y+56), value, col, "consolab.ttf")
        inscription(img, (427, y+22, 466, y+48), "kg", col)
        d.line((34, y+74, 476, y+74), fill=ink, width=4)
    inscription(img, (50, 447, 466, 481), "RAILWAY   /   COKE", ink, gap=18)
    return img


def tare_plate():
    img = plate(512, 128, CHARCOAL, CREAM)
    inscription(img, (34, 29, 479, 99), "TARE  3200 kg", CREAM, gap=9)
    return img


def balance():
    """The light edge below each tick catches the travelling pointer."""
    img = plate(512, 128, CREAM, CHARCOAL)
    d = ImageDraw.Draw(img)
    for n in range(17):
        x = round(256+(n-8)*512*5/108)
        wide = not n % 4
        d.line((x, 68 if wide else 79, x, 103), fill=CHARCOAL, width=6 if wide else 3)
        if not n % 4:
            ink = RED if n == 0 else CHARCOAL
            label = str(n*10)
            half = 11*len(label)
            inscription(img, (x-half, 23, x+half, 59), label, ink, gap=1)
    inscription(img, (90, 35, 129, 56), "kg", CHARCOAL, gap=1)
    return img


def repair_ticket():
    """Paired counterfoils for the two racks in the wash house."""
    paper, ink = (209, 198, 163), (44, 49, 41)
    img = Image.new("RGB", (512, 256), paper)
    d = ImageDraw.Draw(img)
    for x, mark, shift in ((0, "16", "POINTS"), (256, "61", "DAY")):
        d.rectangle((x+5, 5, x+250, 250), outline=ink, width=4)
        d.rectangle((x+15, 15, x+241, 64), fill=ink)
        inscription(img, (x+36, 23, x+220, 57), "RELIEF", paper, gap=19)
        inscription(img, (x+45, 82, x+211, 188), mark, ink, "consolab.ttf", gap=6)
        inscription(img, (x+61, 206, x+195, 234), shift, RED, gap=8)
        d.line((x+31, 193, x+225, 193), fill=ink, width=3)
    return img


def timetable(first, destination):
    """The small printed service sheet is readable up close even at night."""
    ink = (32, 46, 47)
    img = Image.new("RGB", (512, 768), (207, 196, 164))
    draw = ImageDraw.Draw(img)
    draw.rectangle((0, 0, 511, 767), outline=ink, width=14)
    draw.rectangle((22, 22, 489, 124), fill=ink)
    inscription(img, (52, 47, 460, 98), destination, CREAM, gap=7)
    inscription(img, (49, 147, 463, 176), "RELIEF   /   DEPARTURES", ink, gap=19)
    # Follow the two columns down. The right column starts at midday.
    for i, minute in enumerate(range(first, 1440, 120)):
        y = 212+(i % 6)*65
        x = 66+219*(i//6)
        inscription(img, (x, y, x+160, y+41), f"{minute//60:02d}:{minute%60:02d}",
                    ink, "consolab.ttf")
        if i < 6:
            draw.line((47, y+51, 465, y+51), (117, 116, 99), width=2)
    draw.line((256, 205, 256, 589), ink, width=3)
    inscription(img, (94, 619, 418, 649), "JOURNEY   17 MIN", ink, gap=12)
    draw.rectangle((23, 680, 488, 745), fill=RED)
    note = "ROLL OR SLIP" if first == 20 else "RETURN INCLUDED"
    inscription(img, (79, 695, 433, 730), note, CREAM, gap=8)
    # Fit restores the paper aspect on a 44 by 64 board.
    return img.resize((512, 1024), Image.Resampling.LANCZOS)


def route_plate(text):
    img = plate(512, 128, (209, 154, 48), CHARCOAL)
    inscription(img, (43, 30, 469, 99), text, CHARCOAL, gap=10)
    return img


def departure_board():
    img = plate(1024, 512, (39, 41, 38), None)
    dr = ImageDraw.Draw(img)
    # Mechanical split flaps on a board which no longer publishes destinations.
    for x, w, text in ((44, 117, "TIME"), (267, 159, "SERVICE"), (600, 150, "STATUS"), (898, 70, "PL.")):
        inscription(img, (x, 31, x+w, 60), text, OCHRE, gap=35)
    dr.line((26, 79, 992, 79), OCHRE, width=4)
    for i, (time, train, state, track) in enumerate((
            ("06:30", "POST", "HELD", "3"),
            ("07:16", "TRANSFER", "ARRIVED", "2"),
            ("08:20", "GAS WORKS", "2 HOURLY", "4"),
            ("09:10", "LOCAL", "CANCELLED", "1"),
            ("11:55", "LOCAL", "CANCELLED", "1"))):
        y = 102+i*79
        for start, count, msg in ((41, 5, time), (256, 9, train), (589, 9, state), (945, 1, track)):
            for j in range(count):
                x = start+35*j
                dr.rectangle((x, y, x+31, y+58), (17, 20, 20))
                dr.rectangle((x, y, x+31, y+27), (26, 27, 27))
                if j < len(msg):
                    char = msg[j]
                    dx = 10 if char in "I1:" else 4
                    ink = OCHRE if i == 1 else (177, 176, 154)
                    inscription(img, (x+dx, y+8, x+31-dx, y+48), char, ink, "consolab.ttf")
                dr.line((x, y+30, x+31, y+30), (12, 12, 11), width=2)
    return img


def press():
    """The pre-war masthead is also the name Lev uses for the kiosk."""
    field, ink = (188, 179, 145), (42, 43, 36)
    img = Image.new("RGB", (1024, 128), field)
    d = ImageDraw.Draw(img)
    for y in (6, 11, 116, 121):
        d.line((0, y, 1024, y), ink, width=2 if y in (6, 121) else 1)
    inscription(img, (45, 21, 975, 105), "EVENING POST", ink, "timesbd.ttf", gap=5)
    for x in (18, 1005):
        for y in (24, 103):
            d.ellipse((x-4, y-4, x+4, y+4), (103, 75, 51))
            d.ellipse((x-3, y-3, x+3, y+3), (57, 54, 44))
    return img


def arrivals():
    """A printed public order, fixed to the old station pillar.

    The counter and the ruling on the passenger's copy use the same ink.
    """
    field, ink = (183, 182, 158), (30, 47, 53)
    img = Image.new("RGB", (512, 768), field)
    d = ImageDraw.Draw(img)
    d.rectangle((0, 0, 511, 151), fill=ink)
    inscription(img, (29, 37, 383, 72), "RELOCATION", field, gap=16)
    inscription(img, (30, 86, 307, 109), "CITY   /   27", field, gap=24)
    d.line((30, 201, 482, 201), ink, width=4)
    inscription(img, (32, 226, 465, 288), "ARRIVALS", ink, gap=11)
    inscription(img, (30, 325, 306, 355), "REPORT TO", ink)
    inscription(img, (30, 380, 349, 439), "WINDOW", ink)
    d.rectangle((371, 319, 483, 446), ink)
    inscription(img, (394, 339, 458, 426), "2", field)
    for y in (474, 480, 687):
        d.line((30, y, 482, y), ink, width=3)
    for i, text in enumerate(("One allocation per number.", "Present your stamped slip.")):
        inscription(img, (32, 521+i*62, 480, 555+i*62), text, ink, "arial.ttf")
    inscription(img, (31, 706, 260, 729), "WEST     /     02", ink, "consolab.ttf")
    return img.resize((512, 1024), Image.Resampling.LANCZOS)


def window_plate():
    img = plate(512, 128)
    g = ImageDraw.Draw(img)
    g.rectangle((26, 22, 101, 105), fill=OCHRE)
    inscription(img, (41, 34, 84, 93), "2", CHARCOAL)
    inscription(img, (130, 36, 475, 92), "HOUSING", gap=14)
    return img


def coach_tally():
    """Upper platform counter, same 07.16 transfer as Window Two.

    A running range rather than a note spelling out the solution. The
    mistake is where one clerk ended and another started the next pad.
    """
    img = Image.new("RGB", (512, 512), (207, 197, 167))
    d = ImageDraw.Draw(img)
    carbon = (41, 54, 75)
    ruling = (121, 125, 116)
    mono = "consolab.ttf"
    # File holes clear the spring clip at the top of the board.
    d.rectangle((0, 0, 35, 511), (161, 174, 161))
    d.line((39, 0, 39, 512), (143, 57, 47), 2)
    for y in (67, 251, 435):
        d.ellipse((9, y-8, 24, y+8), (67, 56, 44), (216, 208, 188), 2)
    inscription(img, (57, 43, 329, 70), "TRANSFER  /  02", BLUE, gap=14)
    inscription(img, (383, 49, 485, 69), "07.16", carbon, mono)
    inscription(img, (59, 93, 257, 109), "WEST STATION", BLUE, gap=34, style="SemiBold")
    inscription(img, (366, 92, 487, 109), "C27   /   R6", ruling, mono)
    for y in (125, 129, 171, 242, 313, 384):
        d.line((52, y, 490, y), ruling, 2)
    for x in (53, 176, 331, 489):
        d.line((x, 129, x, 384), ruling, 2)
    for x, width, title in ((76, 74, "CAR"), (208, 87, "FIRST"), (371, 76, "LAST")):
        inscription(img, (x, 142, x+width, 159), title, BLUE, gap=26)
    for i, first in enumerate((614, 617, 621)):
        y = 188 + 71*i
        last = (617, 620, 624)[i]
        for x, val in ((84, f"0{i+1}"), (212, first), (370, last)):
            inscription(img, (x, y, x+(56 if x < 160 else 83), y+36), str(val), carbon, mono)
    # Two separate grease-pencil marks, left-to-right across the change of car.
    for x, y in ((370, 188), (211, 259)):
        d.arc((x-15, y-8, x+101, y+43), 31, 378, RED, 4)
    inscription(img, (57, 401, 338, 422), "REPORT DUPLICATES", RED, gap=22)
    inscription(img, (57, 436, 212, 453), "TO CONTROL", RED, gap=22)
    d.line((259, 468, 484, 468), ruling, 2)
    d.line([(281, 469), (329, 429), (314, 470), (339, 451), (348, 468),
            (380, 434), (364, 479), (401, 449), (426, 453)], carbon, 3)
    rng = np.random.default_rng(61702)
    fg = np.asarray(img) + rng.normal(0., 4., (512, 512, 1))
    return Image.fromarray(fg.clip(0, 255).astype(np.uint8))


def counter_pads():
    """A reused carbon from the inbound train and a fresh housing form."""
    rng = np.random.default_rng(1761)
    sheet = Image.new("RGB", (1024,512), (222,211,177))
    d = ImageDraw.Draw(sheet)
    mono = "consolab.ttf"
    blue = (43,65,86)
    sepia = (116,84,65)
    # Fields on the loose sheet must line up with the district board
    # hanging above the waiting room benches.
    d.rectangle((533,17,1004,497),outline=sepia,width=2)
    d.rectangle((545,30,632,110),fill=blue)
    inscription(sheet,(558,42,619,97),"27",(229,222,194),gap=8)
    inscription(sheet,(656,37,959,75),"HOUSING",blue,gap=15)
    inscription(sheet,(658,89,902,104),"WEST  /  WINDOW 2",sepia,mono)
    for i,text in enumerate(("SURNAME", "LAST DISTRICT", "TRAIN / CAR", "TRANSFER NO.")):
        y = 128+i*56
        inscription(sheet,(553,y,553+len(text)*11,y+16),text,sepia,mono)
        d.line((550,y+42,985,y+42),blue,2)
    d.rectangle((546,363,988,481),blue)
    inscription(sheet,(564,381,959,416),"ONE BED PER NUMBER",CREAM,gap=6)
    inscription(sheet,(562,439,896,460),"SURRENDER SPARE SLIPS",CREAM,mono)
    # A used duplicating sheet. The last two numbers are broken at the
    # fold where a clerk tore the leaves off the pad. Earlier pressure
    # marks run slightly out of register with the top sheet.
    dye = (47,64,83)
    d.polygon([(20,14),(486,14),(496,41),(496,489),(450,495),(23,494)],dye)
    mask = Image.new("L",(512,512))
    m = ImageDraw.Draw(mask)
    inscription(mask,(43,48,311,79),"WEST    /    07.16",196,mono)
    inscription(mask,(374,43,467,74),"27",167)
    for y in (112,118,173,249,323,396):
        m.line((38,y,477,y),154,width=2)
    for x in (138,316):
        m.line((x,118,x,396),152,width=2)
    for x,text in ((49,"CAR"),(169,"FROM"),(347,"THRU")):
        inscription(mask,(x,134,x+len(text)*21,156),text,206,mono)
    for i,values in enumerate((("1","550","617"),("2","617","720"))):
        y = 187+i*74
        for j,(x,txt) in enumerate(zip((76,165,339),values)):
            inscription(mask,(x,y,x+38*len(txt),y+48),txt,197 if j else 217,mono)
    inscription(mask,(52,431,346,455),"OFFICE COPY",189,mono,gap=10)
    chalk = np.asarray(mask, dtype=float)
    chalk += np.roll(chalk, (18,-7), axis=(0,1))*.18
    yy,xx = np.indices(chalk.shape)
    chalk *= np.clip(rng.normal(.74,.29,xx.shape),.16,1.)
    # Ink is spent along the header. The handwritten rows press harder
    # into the carbon than the preprinted column titles.
    chalk *= 1.-.94*np.exp(-((yy+xx*.008-147.)/18.)**4)
    strikes = rng.normal(.68,.28,(1,512))
    chalk *= np.where((yy>172)&(yy<324), np.clip(strikes+.12,.48,1.), 1.)
    chalk *= 1.-.87*np.exp(-((xx*.21-yy+204)/8.)**2)
    chalk *= 1.-.64*np.exp(-((xx-260)/6.)**2)
    # A soft pressure crease in the carbon rather than a second ink colour.
    shade = np.exp(-((xx-260)/2.)**2)*36+np.exp(-((xx*.21-yy+204)/2.7)**2)*30
    sheet.paste((198,186,165), (0,0,512,512),
                Image.fromarray(np.clip(chalk+shade,0,255).astype(np.uint8)))
    grain = rng.normal(0,5,(512,1024,1))
    return Image.fromarray(np.clip(np.asarray(sheet)+grain,0,255).astype(np.uint8))


def entry_card(status):
    """Tear-off counterfoil on the Window Two writing slope, seen from the hall."""
    img = Image.new("RGB", (512, 256), (209, 196, 155))
    d = ImageDraw.Draw(img)
    ruling = (124, 109, 83)
    ink = (38, 50, 54)
    number = (109, 46, 37)
    d.rectangle((0, 0, 47, 255), (145, 163, 161))
    for y in (51, 203):
        d.ellipse((14, y-10, 33, y+9), (62, 62, 54), (221, 210, 181), width=2)
    for y in range(2, 255, 9):
        d.line((47, y, 47, y+5), (70, 73, 64), 2)
    for y in (60, 65, 177, 217):
        d.line((61, y, 496, y), ruling, 2)
    for x in (285, 399):
        d.line((x, 65, x, 177), ruling, 2)
    mono = "consolab.ttf"
    inscription(img, (66, 19, 266, 44), "WEST   /   02", ink, gap=11)
    inscription(img, (330, 24, 490, 43), "HOUSING   27", ruling, mono)
    inscription(img, (80, 82, 263, 161), "617", number, mono, gap=5)
    inscription(img, (301, 80, 381, 94), "CANAL", ink, mono)
    inscription(img, (323, 106, 363, 164), "9", ink, mono)
    inscription(img, (413, 80, 485, 94), "STAIR", ink, mono)
    inscription(img, (430, 107, 472, 164), "C", ink, mono)
    inscription(img, (65, 189, 172, 206), "07.16", ink, mono, gap=10)
    inscription(img, (68, 229, 192, 242), "FILE COPY", ruling, mono, gap=12)
    if status:
        # Imperfect rubber imprint with the same paper underneath.
        mask = Image.new("L", (294, 86))
        ImageDraw.Draw(mask).rectangle((2, 2, 291, 83), outline=224, width=6)
        inscription(mask, (19, 18, 275, 69), status, 255, gap=5)
        mask = mask.rotate(7 if status == "ISSUED" else -5,
                           Image.Resampling.BICUBIC, expand=True)
        dye = (34, 62, 81) if status == "ISSUED" else (141, 41, 32)
        rng = np.random.default_rng(617)
        wear = np.clip(rng.normal(.91, .23, (mask.height, mask.width)), 0, 1)
        mask = Image.fromarray((np.asarray(mask)*wear).astype(np.uint8))
        img.paste(dye, (197, 133, 197+mask.width, 133+mask.height), mask)
    rng = np.random.default_rng(7216)
    fg = np.asarray(img) + rng.normal(0, 4, (256, 512, 1))
    return Image.fromarray(fg.clip(0, 255).astype(np.uint8))


def ledger():
    """The cast-iron slot board above the seats has one new paper order."""
    img = plate(1024, 256)
    g = ImageDraw.Draw(img)
    inscription(img, (44, 35, 530, 66), "WEST TERMINAL    /    ALLOCATIONS", gap=18)
    g.line((41, 83, 590, 83), OCHRE, 3)
    for i, (code, detail) in enumerate((("001 - 299", "CANAL   6"), ("300 - 549", "YARD    1"),
                                       ("550 - 720", "CANAL   9"))):
        y = 96+i*42
        g.rectangle((41, y, 589, y+36), fill=(24, 32, 32))
        inscription(img, (64, y+6, 221, y+29), code, OCHRE, "consolab.ttf")
        inscription(img, (349, y+6, 543, y+29), detail, CREAM, "consolab.ttf")
    card = Image.new("RGB", (344, 177), (196, 184, 151))
    d = ImageDraw.Draw(card)
    inscription(card, (22, 17, 258, 45), "NOTICE   27 / 6", RED, gap=12)
    d.line((22, 55, 318, 55), RED, 3)
    inscription(card, (24, 69, 300, 87), "ONLY ONE ISSUE PER NUMBER", CHARCOAL, "consolab.ttf")
    inscription(card, (24, 101, 279, 119), "SURRENDER UNUSED SLIPS", CHARCOAL, "consolab.ttf")
    inscription(card, (24, 133, 191, 151), "AT WINDOW TWO", CHARCOAL, "consolab.ttf")
    for x in (10, 326):
        d.ellipse((x, 7, x+8, 15), (43, 47, 39))
    card = card.convert("RGBA").rotate(2, Image.Resampling.BICUBIC, expand=True)
    img.paste(card, (619, 37), card)
    return img


def service_number():
    # The water board kept its old district plate when the pump hall
    # was requisitioned. No new station or Combine branding here.
    ink, field = (232, 223, 191), (108, 50, 42)
    image = plate(512, 512, field, ink)
    inscription(image, (86, 53, 426, 103), "DRAINAGE", ink, gap=18)
    ImageDraw.Draw(image).line((47, 136, 464, 136), ink, width=4)
    inscription(image, (94, 180, 418, 438), "09", ink, gap=8)
    return image


def water_board():
    """Original switch order, seen from the operators' gallery."""
    img = plate(1024, 512, BLUE, CREAM)
    g = ImageDraw.Draw(img)
    inscription(img, (90, 62, 508, 100), "Nº 9   PUMP HOUSE", gap=9)
    inscription(img, (712, 68, 932, 93), "DELIVERY  /  2", OCHRE, "consolab.ttf")
    g.line((76, 125, 948, 125), CREAM, 3)
    # One live feeder and three mechanically interlocked positions.
    inscription(img, (411, 147, 613, 176), "MAIN", OCHRE, gap=69)
    g.line((512, 188, 512, 257), OCHRE, 9)
    g.line((210, 210, 814, 210), OCHRE, 9)
    for x, caption, detail, w in ((210, "YARD", "RAIL WASH", 172),
                                  (512, "TIE", "60 s   /   60 s", 105),
                                  (814, "RISER C", "DOMESTIC", 204)):
        g.line((x, 210, x, 253), OCHRE, 9)
        g.ellipse((x-12, 240, x+12, 264), CREAM)
        g.ellipse((x-12, 281, x+12, 305), CREAM)
        g.line((x, 294, x+33, 244), CREAM, 7)
        g.line((x, 294, x, 320), CREAM, 7)
        inscription(img, (x-w//2, 335, x+w//2, 380), caption, gap=5)
        inscription(img, (x-100, 404, x+100, 434), detail, OCHRE, "consolab.ttf", gap=5)
    return img


def parcels():
    """A mail round has a colour as well as a number, visible from the stairs."""
    img = plate(512, 128, col=RED)
    g = ImageDraw.Draw(img)
    g.rectangle((36, 27, 141, 98), outline=CREAM, width=5)
    g.line([(39, 30), (89, 69), (139, 30)], fill=CREAM, width=6)
    inscription(img, (180, 26, 477, 100), "WEST  3", gap=14)
    return img


def collection():
    img = plate(512, 128, col=BLUE)
    g = ImageDraw.Draw(img)
    g.line((249, 22, 249, 106), CREAM, 3)
    inscription(img, (35, 27, 220, 101), "06.00", gap=7)
    inscription(img, (278, 28, 468, 56), "CANAL IX", OCHRE, gap=13)
    inscription(img, (278, 71, 470, 99), "CREW ONLY", gap=13)
    return img


def shed_clock():
    # Fixed enamel only. Both hands are small moving brushes.
    img = plate(512, 512, BLUE, None)
    g = ImageDraw.Draw(img)
    g.ellipse((12, 12, 500, 500), CREAM, CHARCOAL, width=5)
    for i in range(60):
        a = i * np.pi/30
        def pt(r):
            return 256+round(r*np.sin(a)), 256-round(r*np.cos(a))
        main = not i % 5
        g.line([pt(225), pt(197 if main else 211)], CHARCOAL, width=9 if main else 3)
        if main:
            x, y = pt(161)
            number = str((i//5) or 12)
            h = 18 if len(number) == 1 else 29
            inscription(img, (x-h, y-23, x+h, y+23), number, CHARCOAL, gap=3)
    inscription(img, (220, 175, 292, 194), "WEST", RED, gap=28)
    g.ellipse((240, 240, 272, 272), RED)
    return img


def filing():
    img = plate(512, 128, RED)
    inscription(img, (31, 31, 477, 94), "PAID RETURNS", gap=11)
    return img


def extension_card():
    """The numbers of public desks, typed on a replacement exchange card."""
    img = Image.new("RGB", (512, 384), (200, 191, 158))
    ink = (55, 54, 48)
    g = ImageDraw.Draw(img)
    g.rectangle((12, 12, 499, 371), outline=ink, width=5)
    g.rectangle((16, 14, 496, 82), fill=ink)
    inscription(img, (75, 28, 437, 68), "WEST EXCHANGE", CREAM, gap=11)
    for y, name, number in ((111, "ALLOCATIONS", "14"), (192, "LEFT LUGGAGE", "41"), (282, "CONTROL", "03")):
        inscription(img, (39, y, 39+27*len(name), y+39), name, ink, family="courbd.ttf")
        inscription(img, (415, y-1, 474, y+40), number, ink, family="courbd.ttf")
    for y in (242, 249):
        g.line([(36, y), (214, y-3), (292, y-2), (374, y-4)], fill=(49, 65, 93), width=4)
    # Store a power-of-two mip chain. The face fits the original 4:3 card.
    return img.resize((512, 512), Image.Resampling.LANCZOS)


PATINA = (39, 77, 69)
IVORY = (218, 207, 169)


def alterations_cards():
    """Two sheets hanging either side of the shears. The public rota
    and the clerk's carbon are different halves of one 512px atlas.
    """
    sheets = Image.new("RGB", (512, 512))
    ink = (42, 43, 53)
    purple = (65, 54, 85)
    for copy in (False, True):
        paper = Image.new("RGB", (256,512), (183,181,171) if copy else (201,194,160))
        dr = ImageDraw.Draw(paper)
        def type_at(box, words, colour=ink):
            inscription(paper, box, words, colour, family="courbd.ttf")
        dr.ellipse((120,17,136,33), fill=(94,78,61))
        dr.ellipse((121,19,135,33), fill=(51,50,46))
        type_at((22,44,157,64), "MARKET POST" if copy else "STAIR   C")
        type_at((186,44,234,64), "27 W")
        dr.line((18,79,237,79),ink,4)
        if copy:
            inscription(paper,(20,94,232,130),"ISSUE",purple,gap=32)
            type_at((22,161,73,180),"NO.")
            type_at((98,143,229,189),"114",purple)
            dr.line((18,208,236,208), purple, 2)
            type_at((24,229,207,249),"OCCUPANCY",purple)
            type_at((24,267,221,288),"CONFIRMED",purple)
            dr.line((19,307,236,307),purple,2)
            type_at((24,330,225,354),"1   PARCEL",purple)
            # The clerk's double impression crossing the signature.
            dr.ellipse((34,362,139,465),outline=RED,width=4)
            dr.arc((40,369,144,465),201,472,RED,2)
            type_at((56,393,116,435),"CP",RED)
            dr.line([(155,441),(183,379),(180,421),(211,377),(199,429),(228,415)],
                    purple,4,joint="curve")
            type_at((159,464,227,478),"COPY")
        else:
            inscription(paper,(20,94,235,133),"WORK",gap=56,ink=BLUE)
            for y, shift, when, name in ((155,"DAY","05.30","AGNES"),(268,"NIGHT","17.30","MARTA")):
                dr.line((19,y,236,y),ink,2)
                type_at((24,y+14,96,y+33),shift)
                type_at((158,y+14,229,y+33),when)
                type_at((25,y+52,221,y+91),name,BLUE)
            dr.line((19,383,236,383),ink,2)
            type_at((24,396,216,413),"RETURNS BOX")
            type_at((35,425,143,470),"114",RED)
            dr.arc((18,414,157,488),155,502,RED,width=3)
        raster = np.asarray(paper, dtype=np.float32)
        raster[251:255] *= .83
        raster[255:258] *= 1.08
        rng = np.random.default_rng(114+int(copy))
        raster += rng.normal(0,4.7,(512,256,1))
        raster *= np.interp(np.arange(512), [0,37,349,473,511],
                            [.87,1,.99,.95,.8])[:,None,None]
        sheets.paste(Image.fromarray(np.clip(raster,0,255).astype(np.uint8)), (256*int(copy),0))
    return sheets


def vacancy_return():
    """The kitchen has pinned up its carbon, not another enamel sign.

    Top corners are held by two flat tacks. At an oblique angle a person
    in the soup queue should be able to pick out the number and surname.
    """
    w,h = 512,512
    ink = (56,53,72)
    buff = (218,211,182)
    img = Image.new("RGB", (w,h), buff)
    dr = ImageDraw.Draw(img)
    for x in (34,478):
        dr.ellipse((x-12,17,x+12,41),fill=(125,113,93))
        dr.ellipse((x-11,14,x+11,36),fill=(60,58,55))
        dr.arc((x-10,15,x+10,35),198,315,fill=CREAM,width=3)
    def type_line(box,words,colour=ink):
        inscription(img,box,words,colour,family="courbd.ttf")
    type_line((83,34,330,56),"HOUSING / 27 W")
    type_line((368,35,444,56),"C  3",RED)
    dr.line((32,72,480,72),ink,4)
    inscription(img,(36,90,466,138),"NIGHT RETURN",ink,gap=18)
    for k in (156,254,336,432):
        dr.line((33,k,479,k),ink,2)
    dr.line((173,157,173,254),ink,2)
    type_line((44,165,104,182),"BED")
    type_line((49,195,147,242),"23",RED)
    type_line((195,166,413,183),"ABSENCE REPORTED")
    type_line((194,205,455,234),"MON  TUE  WED")
    type_line((42,268,264,285),"WITNESS / LINE")
    type_line((42,297,330,326),"F. VARGA")
    # A pencilled oval circles the signatory, not the missing tenant.
    dr.arc((21,288,365,346),167,503,fill=RED,width=4)
    dr.arc((18,284,363,347),20,127,fill=RED,width=2)
    type_line((42,359,208,376),"ALLOWANCE")
    type_line((42,390,443,412),"1 ADJOINING BERTH")
    type_line((42,453,262,469),"STAIR COPY  /  23")
    # Fold across the horizontal rule, slight variations in the transfer
    # of the carbon. Use fixed print defects across map rebuilds.
    raster = np.asarray(img).astype(float)
    raster[250:253] *= .89
    raster[255:258] *= 1.06
    raster[:,251:254] *= .96
    raster[:,254:256] *= 1.04
    grain = np.random.default_rng(2306).normal(0,3.6,(h,w,1))
    return Image.fromarray(np.clip(raster+grain,0,255).astype(np.uint8))


def meal_notice(which):
    """Residents' enamel tariff. Only the four-number strip can move."""
    if which == "strip":
        img = Image.new("RGB", (512, 256), (217, 202, 163))
        for i, digit in enumerate("3456"):
            left = 128*i
            inscription(img, (left+28, 54, left+100, 202), digit, (108, 42, 26))
        return img
    if which == "soup":
        img = plate(512, 256, PATINA, IVORY)
        inscription(img, (43, 42, 466, 127), "BEAN SOUP", IVORY, gap=4)
        d = ImageDraw.Draw(img)
        d.line((42, 151, 468, 151), IVORY, 2)
        inscription(img, (65, 171, 444, 210), "BLUE STUB  OR", IVORY, gap=20)
    elif which == "tokens":
        img = plate(512, 256, PATINA, IVORY)
        inscription(img, (51, 78, 458, 173), "TOKENS", IVORY)
    else:
        raise ValueError(which)
    return img


def bend_marker(left):
    """Older traffic enamel under the rails. Readable even through dirty glass."""
    plate_face = plate(512, 256, (37, 43, 43), (167, 144, 95))
    g = ImageDraw.Draw(plate_face)
    for x in (51, 189, 327):
        g.polygon([(x, 127), (x+69, 35), (x+128, 35), (x+62, 127),
                   (x+128, 220), (x+69, 220)], (225, 182, 94))
    # Spalled enamel and a few scratches left by a high load.
    for x, y, w in ((47, 136, 41), (100, 81, 19), (257, 66, 14),
                    (421, 208, 48), (217, 214, 41), (95, 213, 115)):
        g.line((x,y,x+w,y-3), fill=(85, 70, 54), width=2)
    return plate_face if left else plate_face.transpose(Image.Transpose.FLIP_LEFT_RIGHT)


def seed_tag():
    img = Image.new("RGB", (256,128), (202,185,143))
    p = ImageDraw.Draw(img)
    for n in range(2):
        x = 18+219*n
        p.ellipse((x-4,11,x+4,19), fill=(89,77,56))
        p.line((x-2,12,x+2,14), fill=(163,155,146))
    inscription(img, (99,13,162,69), "H.", CHARCOAL, "segoeprb.ttf")
    inscription(img, (22,80,233,108), "Stair C", CHARCOAL, "segoeprb.ttf", gap=10)
    return img


def impound(description="MEDICAL SUPPLIES", number="C - 314", *, office="DISTRICT 27"):
    """A duplicate of the inspection docket, fixed to the glass."""
    img = Image.new("RGB", (512, 512), (218, 208, 177))
    dr = ImageDraw.Draw(img)
    dr.rectangle((28, 27, 483, 484), outline=CHARCOAL, width=5)
    dr.rectangle((29, 28, 482, 95), fill=CHARCOAL)
    inscription(img, (59, 45, 453, 76), office, CREAM, gap=48)
    inscription(img, (58, 132, 455, 185), "SEIZED", RED, gap=29)
    inscription(img, (66, 214, 435, 239), description, CHARCOAL, family="courbd.ttf")
    for y in (282, 329, 376):
        dr.line((54, y, 457, y), fill=CHARCOAL, width=1)
    dr.ellipse((290, 312, 446, 452), outline=RED, width=10)
    inscription(img, (321, 356, 416, 403), "03", RED)
    inscription(img, (55, 422, 240, 450), number, CHARCOAL, family="courbd.ttf")
    return img


def chemist_board():
    """Pre-war porcelain lettering follows the original shop mullions."""
    img = plate(1024, 128, PATINA, IVORY)
    inscription(img, (70, 23, 954, 102), "CHEMIST", IVORY, family="georgiab.ttf", gap=57)
    return img


def vial_slot():
    """Pair the return hatch with the old bottle mark on the yard board."""
    img = plate(512, 128, PATINA, IVORY)
    g = ImageDraw.Draw(img)
    g.line((95, 21, 95, 107), fill=IVORY, width=2)
    g.rectangle((41, 23, 67, 28), fill=IVORY)
    g.polygon(((45, 32), (63, 32), (63, 48), (74, 58), (74, 99),
               (70, 103), (38, 103), (34, 99), (34, 58), (45, 48)), fill=IVORY)
    g.rectangle((39, 64, 69, 91), fill=PATINA)
    inscription(img, (121, 39, 478, 90), "EMPTY VIALS", IVORY, family="georgiab.ttf", gap=18)
    return img


def chemist_deliveries():
    """Old receiving instructions. A slip of packing paper updates the entrance."""
    img = plate(1024, 512, PATINA, IVORY)
    g = ImageDraw.Draw(img)
    g.line((273, 53, 273, 451), fill=IVORY, width=4)
    # The shop used to accept a delivery at the back of the yard.
    # A pair of returnable bottles echoes the dispensing drawer.
    for x, top, bottom, w in ((72, 113, 383, 90), (177, 203, 383, 56)):
        mid, neck = x+w//2, w//5
        shoulder = top+(bottom-top)//3
        g.polygon(((mid-neck, top+23), (mid+neck, top+23),
                   (mid+neck, shoulder-12), (x+w, shoulder+13),
                   (x+w, bottom-5), (x+w-6, bottom), (x+6, bottom),
                   (x, bottom-5), (x, shoulder+13), (mid-neck, shoulder-12)), IVORY)
        g.rectangle((mid-neck-5, top, mid+neck+5, top+16), fill=IVORY)
        g.rectangle((x+7, shoulder+34, x+w-7, bottom-29), fill=PATINA)
    inscription(img, (336, 75, 951, 135), "D E L I V E R I E S", IVORY)
    inscription(img, (322, 174, 964, 252), "COURTYARD", IVORY, family="georgiab.ttf")
    g.line((329, 284, 951, 284), fill=IVORY, width=4)
    g.polygon(((316, 329), (967, 304), (960, 430), (333, 444)), (27, 38, 36))
    g.polygon(((312, 321), (960, 295), (954, 419), (326, 435)), (208, 193, 154))
    for x, y in ((337, 336), (935, 313)):
        g.ellipse((x-6, y-6, x+6, y+6), fill=CHARCOAL)
    inscription(img, (377, 355, 585, 392), "through", CHARCOAL, family="courbd.ttf")
    inscription(img, (615, 332, 907, 393), "ROOMS", RED, gap=11)
    return img


def fleet():
    # Separate porcelain letters survive the loss of municipal service.
    field, ink = (43, 68, 64), (204, 201, 170)
    img = plate(1024, 128, field, ink)
    inscription(img, (50, 32, 974, 96), "MUNICIPAL   TRAMWAYS", ink, gap=13, style="SemiBold")
    return img


def tram_blind(destination):
    img = plate(1024, 256, (34, 43, 42), (177, 169, 139))
    g = ImageDraw.Draw(img)
    # The old route number hasn't changed, but the sign was put back
    # on its hooks with a rough red cross after the service closed.
    g.rectangle((40, 30, 232, 226), fill=(183, 175, 151))
    inscription(img, (79, 44, 194, 211), "6", CHARCOAL, style="SemiBold")
    inscription(img, (266, 60, 961, 193), destination, CREAM, gap=8)
    for off in (-1, 1):
        g.line((58, 133-83*off, 211, 126+83*off), fill=(144, 53, 32), width=12)
    return img


def former_tram():
    img = plate(1024, 512, (192, 185, 159), BLUE)
    g = ImageDraw.Draw(img)
    g.rectangle((28, 27, 996, 101), fill=BLUE)
    inscription(img, (58, 41, 597, 89), "TRAMWAYS   /   6", CREAM, gap=9)
    inscription(img, (709, 51, 965, 82), "WEEKDAYS", CREAM, gap=15)
    entries = (("05", "16   29   42   55"), ("06", "08   21   34   47"),
               ("07", "00   11   22   33   44   55"), ("08", "06   17   28   39   50"),
               ("09", "01   16   31   46"), ("10", "01   16   31   46"))
    for i, (hour, row) in enumerate(entries):
        y = 118+60*i
        g.line((40, y+50, 590, y+50), fill=(119, 120, 105), width=2)
        inscription(img, (50, y+4, 101, y+43), hour, BLUE)
        inscription(img, (144, y+8, 144+int(17*len(row)), y+40), row, CHARCOAL)
    g.line((121, 113, 121, 473), fill=BLUE, width=3)
    for y, stop in ((147, "WEST STN."), (273, "MARKET"), (411, "CANAL 9")):
        if y != 411:
            g.rectangle((656, y, 666, y+127), fill=BLUE)
        g.ellipse((640, y-18, 681, y+21), fill=CREAM, outline=BLUE, width=8)
        inscription(img, (705, y-19, 946, y+19), stop, BLUE)
    # This paper strip sits over the old table. Keep the destination
    # and the hand-marked pedestrian route visible after the withdrawal.
    g.polygon(((32, 227), (595, 183), (596, 327), (46, 351)), fill=(158, 148, 118))
    g.polygon(((32, 220), (592, 178), (603, 319), (41, 342)), fill=(216, 206, 174))
    inscription(img, (78, 231, 565, 291), "NO SERVICE", RED, gap=12)
    # A hand-drawn arrow at the bottom sends pedestrians west to
    # the crossing. The last digit has to stay clear at a distance.
    g.line(((932, 453), (893, 457), (788, 455), (720, 460)), fill=RED, width=9)
    g.line(((765, 441), (716, 460), (768, 472)), fill=RED, width=9)
    return img


def bank_letters():
    """Three generations remain on the same street. Stair letters came
    with the house. The Baltic surrendered the serving counter later.
    The posting on B came after the order to account for every bed.
    """
    for key,letter in (("bank_c","C"),("bank_b","B")):
        face=plate(256,256,(28,52,65),CREAM)
        inscription(face,(72,47,181,162),letter,CREAM,family="georgiab.ttf")
        ImageDraw.Draw(face).line((44,181,212,181),CREAM,2)
        inscription(face,(63,195,193,216),"STAIR",CREAM,gap=71)
        yield key,face
    face=plate(512,128,(28,52,65),CREAM)
    d=ImageDraw.Draw(face)
    d.line((373,14,373,113),CREAM,2)
    inscription(face,(40,36,335,87),"STAIR",CREAM,gap=49)
    inscription(face,(405,25,463,99),"C",CREAM,family="georgiab.ttf")
    yield "bank_address",face

    # The second sign occupies an old painted fascia. Those who can
    # produce a blue stub know to queue at the smaller counter inside.
    face=plate(512,128,(51,69,55),IVORY)
    inscription(face,(44,33,469,95),"CANTEEN",IVORY,gap=24)
    yield "bank_counter",face
    face=Image.new("RGB",(256,512),(216,206,174))
    d=ImageDraw.Draw(face)
    d.rectangle((11,13,243,496),outline=CHARCOAL,width=2)
    d.rectangle((12,14,242,74),fill=CHARCOAL)
    inscription(face,(27,31,227,55),"CITY  27",CREAM,gap=55)
    inscription(face,(34,100,220,134),"MEALS",CHARCOAL,gap=36)
    inscription(face,(30,163,226,181),"ONE PER STUB",CHARCOAL)
    d.line((20,202,236,202),CHARCOAL,3)
    d.rectangle((37,226,217,283),fill=(62,89,109))
    for x in range(39,217,12):
        d.line((x,264,x+5,264),CREAM,1)
    inscription(face,(72,235,183,256),"BLUE",CREAM,gap=71)
    inscription(face,(27,305,228,324),"SURRENDER",CHARCOAL)
    inscription(face,(27,341,228,360),"AT THE HATCH",CHARCOAL)
    d.line((25,383,228,383),CHARCOAL,2)
    inscription(face,(25,414,221,442),"KEEP IN LINE",RED,gap=7)
    inscription(face,(35,462,186,478),"ISSUE    9/C",CHARCOAL,family="courbd.ttf")
    yield "bank_meals",face

    # The order and the seal are separate. The paper has no blank
    # field a player could plausibly use as a working control.
    face=Image.new("RGB",(256,384),(205,194,162))
    d=ImageDraw.Draw(face)
    d.rectangle((12,13,243,370),outline=CHARCOAL,width=3)
    d.rectangle((13,14,241,66),fill=CHARCOAL)
    inscription(face,(32,29,223,49),"CIVIL PROTECTION",CREAM,gap=7)
    inscription(face,(22,91,233,132),"VACATED",RED,gap=5)
    d.line((25,148,229,148),RED,3)
    for y,text in enumerate(("RESIDENTS OF B","REPORT TO PORTER","AT STAIR C","BRING PAPERS")):
        inscription(face,(25,175+26*y,25+12*len(text),191+26*y),text,CHARCOAL,family="courbd.ttf")
    d.ellipse((151,269,229,347),outline=RED,width=5)
    inscription(face,(170,297,210,319),"09",RED)
    inscription(face,(27,327,136,343),"27 / IX B",CHARCOAL,family="courbd.ttf")
    yield "bank_seal",face.resize((256,512),Image.Resampling.LANCZOS)


def designs():
    yield from bank_letters()
    yield "trams", fleet()
    yield "feeder", pointer("FEEDER  2", dark=True)
    yield "tram_stop", tram_blind("CANAL 9")
    yield "tram_end", tram_blind("WEST STATION")
    yield "tram_schedule", former_tram()
    yield "west", title()
    yield "baggage", pointer("BAGGAGE")
    yield "gallery", pointer("GALLERY", "up")
    yield "exit", pointer("EXIT", "down")
    yield "inspection", pointer("CONTROL", "down", dark=True)
    yield "platforms", pointer("TRAINS", "down")
    yield "parcels", pointer("PARCELS")
    yield "staff", pointer("STAFF ONLY", None, dark=True)
    yield "counter", pointer("CLAIMS")
    yield "mail_turn", pointer("OFFICE", "left", dark=True)
    yield "mail_office", pointer("MAIL OFFICE", dark=True)
    yield "loading", pointer("LOADING", dark=True)
    for bank in range(4):
        yield f"rack{bank}", pointer(f"{bank*12+1:02} - {(bank+1)*12:02}", dark=True)
    yield "hall", pointer("HALL", "left")
    yield "workshop", pointer("REPAIRS", dark=True)
    yield "workshop_turn", pointer("REPAIRS", "left", dark=True)
    yield "paper", press()
    yield "arrivals", arrivals()
    yield "canal", pointer("CANAL 9")
    yield "works", service_number()
    yield "station", pointer("STATION")
    yield "pumps", pointer("PUMP ROOM", dark=True)
    yield "intake", pointer("INTAKE", dark=True)
    yield "fill", pointer("WATER", dark=True)
    yield "bleed", pointer("BLEED", dark=True)
    yield "yard", pointer("YARD", dark=True)
    yield "riser", pointer("RISER C", dark=True)
    yield "tie", pointer("TIE", dark=True)
    yield "circuit", water_board()
    yield "shift", pointer("DUTY ROOM", dark=True)
    yield "footway", pointer("FOOTBRIDGE", "left", dark=True)
    yield "cant", pointer("CANTEEN", dark=True)
    yield "stairc", pointer("STAIR  C", dark=True)
    yield "stairb", pointer("STAIR  B", dark=True)
    yield "towpath", pointer("QUAY")
    yield "lower617", pointer("617", dark=True)
    yield "bunks", pointer("BUNKS", dark=True)
    yield "laundry", pointer("LAUNDRY", dark=True)
    yield "gw_beam", balance()
    yield "gw_issue", pointer("ISSUE")
    yield "gw_dry", pointer("DRYING", "right", dark=True)
    yield "gw_linen", pointer("LINEN", dark=True)
    yield "gw_jobs", repair_ticket()
    yield "gw_repair", pointer("REPAIRS", "down", dark=True)
    yield "gw_eleven", pointer("SIZE  11", dark=True)
    yield "gw_return", pointer("RETURNS", dark=True)
    yield "gw_wet", pointer("WASH")
    yield "gw_yard", pointer("GAS WORKS", dark=True)
    yield "gw_train", pointer("TRAINS")
    yield "gw_exit", pointer("YARD")
    yield "gw_west", pointer("TRAINS", "left")
    yield "gw_turn", pointer("LAUNDRY", "right")
    yield "gw_scale", pointer("SCALES", dark=True)
    yield "gw_docket", cargo_sheet()
    yield "gw_kerb", tare_plate()
    yield "gw_gate", pointer("DISPATCH")
    yield "gw_heating", pointer("RETURN", dark=True)
    yield "wash", pointer("WASH ROOM", dark=True)
    yield "porter", pointer("PORTER", dark=True)
    yield "return_tray", pointer("TRAYS", "down", dark=True)
    for plate_name in ("soup", "tokens", "strip"):
        yield "meal_"+plate_name, meal_notice(plate_name)
    yield "vacancy_return", vacancy_return()
    yield "mail", pointer("MAIL DEPOT")
    yield "dispatch", pointer("DISPATCH", dark=True)
    yield "returns", pointer("RETURNS")
    yield "records", pointer("RECORDS", dark=True)
    yield "quayexit", pointer("CANAL  IX")
    yield "collection", collection()
    yield "mailband", parcels()
    yield "shed_clock", shed_clock()
    yield "returns_box", filing()
    yield "pit", pointer("PIT", "down", dark=True)
    yield "extension", extension_card()
    yield "chemist", chemist_board()
    yield "rx_yard", chemist_deliveries()
    yield "impound", impound()
    yield "bond", impound("PERSONAL EFFECTS", "W - 081", office="CIVIL PROTECTION")
    yield "bend_left", bend_marker(True)
    yield "bend_right", bend_marker(False)
    yield "garden_hold", impound("SEED AND PRODUCE", "A - 096")
    yield "garden_seed", seed_tag()
    yield "one_patient", pointer("ONE AT A TIME")
    yield "volts", pointer("12 V", dark=True)
    yield "rx_rooms", pointer("ROOMS", dark=True)
    yield "phones", pointer("TELEPHONE")
    yield "closed", pointer("CLOSED", dark=True)
    yield "return_glass", vial_slot()
    yield "refund", pointer("1 TOKEN")
    yield "registry", window_plate()
    yield "entry_tally", coach_tally()
    for state, mark in (("open", ""), ("issued", "ISSUED"), ("amended", "AMENDED")):
        yield "entry_"+state, entry_card(mark)
    yield "ledger", ledger()
    yield "to_works", route_plate("GAS WORKS")
    yield "to_west", route_plate("WEST STN.")
    yield "timetable_out", timetable(20, "GAS WORKS")
    yield "timetable_back", timetable(80, "WEST STATION")
    yield "ochre", Image.new("RGB", (256, 256), (214, 155, 42))
    yield "time", departure_board()
    for i in range(1, 5):
        yield f"platform{i}", number(i)


def build(game, preview=None):
    out = game / "materials" / SERIES
    out.mkdir(parents=True, exist_ok=True)
    if preview:
        preview.mkdir(parents=True, exist_ok=True)
    for key, panel in designs():
        paper = key.startswith(("entry_", "garden_")) or key in ("vacancy_return","bank_seal","bank_meals","bond")
        if not paper:
            panel = aging(panel, key)
        if preview:
            panel.save(preview / (key + ".png"))
        # Hammer reduces shifts modulo the texture size. A clamped
        # sampler would turn the whole sign into its first border texel.
        write_vtf(str(out / (key+".vtf")), np.array(panel.convert("RGBA")), 0x10, False)
        path = f"{SERIES}/{key}"
        mat = ('"LightmappedGeneric"\n{\n'
               f'    "$basetexture" "{path}"\n'
               '    "$surfaceprop" "' + ("paper" if paper else "metal") + '"\n}\n')
        (out / (key+".vmt")).write_text(mat, encoding="ascii", newline="\n")


if __name__ == "__main__":
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument("--game", required=True, type=Path)
    p.add_argument("--preview", type=Path)
    args = p.parse_args()
    build(args.game, args.preview)
