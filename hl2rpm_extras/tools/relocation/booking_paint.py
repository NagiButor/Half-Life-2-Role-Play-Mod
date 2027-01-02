"""Sign painters' plates, conversion notices and wear at the West Station desk.

The relief lettering outside is in booking_iron. The stone tablet inside
predates the raised concourse, as do the two surviving ticket fascias.
Keep railway wayfinding in the railway shop and the security plates in HL2.
"""
from __future__ import annotations

import zlib

from PIL import Image, ImageDraw
import numpy as np


def field(key, size):
    rng = np.random.default_rng(zlib.crc32(key.encode()))

    def grain(nx, ny):
        fine = rng.normal(size=(ny, nx)).astype(np.float32)
        return np.asarray(Image.fromarray(fine).resize(size, Image.Resampling.BICUBIC))
    return grain


def stone_name(write):
    size = (1024, 256)
    noise = field("attic", size)
    y, x = np.mgrid[:256, :1024]
    layers = noise(27, 9)*4 + noise(123, 14)*6 + noise(76, 38)*4 + noise(1024, 256)*6.7
    shade = 1.-.23*np.exp(-y/31)-.12*(1.-x/1024)
    raw = (np.array([186,168,139])+layers[..., None])*shade[..., None]
    plate = Image.fromarray(raw.clip(0,255).astype("uint8"))
    pen = ImageDraw.Draw(plate)
    # Square cut recess at the edge, shadow on the upper inside bevel and a thin line of sunlight.
    for offset, ink in ((12, (98, 82, 64)), (18, (216, 198, 161))):
        pen.rectangle((offset,offset,1024-offset,256-offset), outline=ink, width=5)
    for x0 in (107,917):
        pen.polygon([(x0-10,128), (x0,112), (x0+10,128), (x0,144)], (87,72,50))
    for dy, col in ((5,(231,214,175)),(-3,(62,51,39)),(0,(45,41,32))):
        write(plate, (145, 75+dy, 879, 183+dy), "WEST STATION", col, "timesbd.ttf", gap=12)
    return plate


def timber(key, size, across=1.):
    """Long grain following the member. The counter has no floorboard seams."""
    noise = field(key,size)
    w, h = size
    y, x = np.mgrid[:h, :w]
    grain = y/across+noise(4,4)*4.7+noise(10,9)*1.4
    winter = (.49+.5*np.sin(grain*.57 + 1.54*np.sin(grain*.143) + noise(5,75)))**5
    grain = 6.4*noise(6,int(h*.8)) + 3.9*noise(21,h) + 3.4*noise(w,h)
    colour = np.array([75.,43.,25.])+np.stack((grain, grain*.73, grain*.49), axis=2)
    return colour + (noise(9,5)*6.-winter*7.8)[...,None]


def booking_bay(write, number):
    w, h = 1024, 256
    noise = field("teller"+number,(w,h))
    board = timber("oak"+number,(w,h),1.13)
    y, x = np.mgrid[:h,:w]
    # Faded shellac and the old painter's gilt. The stock runs in the
    # same direction on both windows, but they aren't copies of one board.
    board *= (.98-.4*np.exp(-y/43.))[...,None]
    plate = Image.fromarray(board.clip(0,255).astype("uint8"))
    ink = (207, 171, 106)
    p = ImageDraw.Draw(plate)
    for start, end in ((32, 391),(633,992)):
        for z in (47, 208):
            p.line((start,z,end,z), ink, 3)
        for u in (start, end):
            p.ellipse((u-4, 123, u+4, 131), fill=ink)
    for r, thick in ((111, 3), (103, 6)):
        p.ellipse((512-r,128-r,512+r,128+r), outline=ink,width=thick)
    for d, color in ((5,(42,26,18)), (0, (224,191,126))):
        write(plate,(57,93+d,369,160+d),"PÉNZTÁR",color,"timesbd.ttf",gap=10)
        write(plate,(650,93+d,964,160+d),"TICKETS",color,"timesbd.ttf",gap=15)
        write(plate,(463,57+d,561,194+d),number,color,"timesbd.ttf")
    worn = np.clip((noise(101,41)+noise(481,178)+noise(w,h)-2.83)*.49,0,.93)
    result = np.asarray(plate)*(1.-worn[...,None])+board*worn[...,None]
    return Image.fromarray(result.clip(0,255).astype("uint8"))


def bureau(write):
    """A folded, stencilled strip. Same numbering as the carbon."""
    img = Image.new("RGB", (1024, 256), (41, 48, 54))
    p = ImageDraw.Draw(img)
    ivory, black, safety = (222,219,198), (29,35,38), (208,169,64)
    p.rectangle((0, 0, 235, 255), fill=safety)
    write(img, (23,54,205,199), "02", black, style="Bold Condensed")
    p.rectangle((240,0,249,255), fill=safety)
    write(img, (297, 41, 965, 162), "HOUSING", ivory, gap=8)
    # The narrow secondary line is for the queue. Keep only the primary
    # word legible from the gate. The old board has been screwed through.
    write(img, (305, 196, 879, 228), "TRANSFER  REGISTRATION", (179,179,159),
          gap=28, style="SemiBold")
    for x in (15,1008):
        for y in (16,239):
            p.ellipse((x-8,y-8,x+7,y+7), (17,23,24))
            p.ellipse((x-7,y-8,x+5,y+4), (120,119,99))
            p.line((x-5,y-5,x+4,y+2), (45,42,41), width=2)
    return img


def shutter_order(write):
    """Notice at the former third ticket window, visible by Judit's place."""
    noise = field("suspension",(512,512))
    p = Image.new("RGB", (512,512), (195,186,151))
    pen = ImageDraw.Draw(p)
    ink, oxide = (52,50,45), (125,55,33)
    write(p,(48,53,462,78),"WEST   /   HOUSING   OFFICE",ink,"courbd.ttf")
    pen.line((44,98,465,98), ink, 4)
    write(p,(48,127,462,185),"WINDOW 3",ink,"courbd.ttf")
    write(p,(50,210,331,247),"NIGHT  SHIFT",ink,"courbd.ttf")
    for y, line in ((295,"Hold your place in line."),(333,"Have time card ready.")):
        write(p,(51,y,51+len(line)*16,y+24),line,ink,"cour.ttf")
    # The order changed after the sheet was run off.
    stamp = Image.new("RGBA",(278,105))
    ImageDraw.Draw(stamp).rectangle((3,4,273,99),outline=oxide,width=6)
    write(stamp,(22,18,254,83),"CLOSED",oxide,"courbd.ttf")
    stamp = stamp.rotate(8,expand=True,resample=Image.Resampling.BICUBIC)
    p.paste(stamp,(170,367),stamp)
    for x in (62,449):
        pen.ellipse((x-6,15,x+6,27),fill=(61,58,48))
    y,x = np.mgrid[:512,:512]
    fold = (np.exp(-np.abs(y-259)/8)*(-22)+np.exp(-np.abs(y-249)/6)*17)
    patina = noise(512,512)*5.3+noise(21,8)*6.7+fold
    worn = np.asarray(p).astype(float)+patina[...,None]
    return Image.fromarray(worn.clip(0,255).astype("uint8"))


def deck(key, width, depth, centre=False):
    size = (1024, 256)
    board = timber(key, size, .82)
    noise = field(key, size)
    y,x = np.mgrid[:256,:1024]
    # Passenger looks east. Texture x runs to their right (-Y), the
    # clerk's edge is at y=0. Hand polish and chipped shellac follow
    # actual writing positions rather than a repeating wear tile.
    along = width*x/1024
    reach = depth*(1.-y/256.)
    rub = np.exp(-reach/4.7)*(.91+.17*noise(10,5))
    if centre:
        rub += .58*np.exp(-((reach-9.)**2)/73.)*np.minimum(1,abs(along-32.)/18)
        # Circular stain immediately beside the mug and a smaller ring
        # carried by its wet base. Ink is concentrated below the feed.
        for a,r in ((9.9,21.),(8.68,22.7)):
            radius = np.sqrt((along-a)**2+(reach-r)**2)
            rub -= (.51+.31*noise(86,28))*np.exp(-((radius-1.92)**2)/.042)
        rub -= .36*np.exp(-((along-32)**2)/68.-((reach-4)**2)/9.)
    else:
        rub += .21*np.exp(-((reach-14.)**2)/160)*np.exp(-((along-width*.5)**2)/2800.)
    worn = np.clip(rub+.11*noise(27,11)+.075*noise(256,138),-.7,1.)
    board += np.stack((worn*66,worn*51,worn*29),axis=2)
    return Image.fromarray(board.clip(0,255).astype("uint8"))


def shop(write):
    for number in ("1","3"):
        yield "cash_"+number, booking_bay(write,number)
    yield "bureau", bureau(write)
    yield "shift_return", shutter_order(write)
    yield "deck_open", deck("working",64,33,True)
    yield "deck_left", deck("handover",189,49)
    yield "deck_right", deck("return",189,49)
