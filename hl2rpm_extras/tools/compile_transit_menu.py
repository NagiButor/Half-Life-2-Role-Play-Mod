"""Build the seamless title shadow for the Relocation VGUI.

The backdrop references the game wall and existing logo directly.
"""
import argparse
from pathlib import Path
import struct

import numpy as np
from PIL import Image, ImageDraw, ImageFilter, ImageFont

ROOT = Path(__file__).resolve().parents[1]
MENU = ROOT / "materials/vgui/hl2rpm/menu"
CLAMPT, NOMIP, NOLOD, ALPHA = 8, 256, 512, 8192


def plate(name, width, height, pixels):
    """VTF 7.2 BGRA8888, one mip, no thumbnail."""
    if len(pixels) != width * height * 4:
        raise ValueError(name)
    flags = CLAMPT | NOMIP | NOLOD | ALPHA
    header = struct.pack("<4sIIIHHIHH4x3f4xfIBiBBH", b"VTF\0", 7, 2, 80,
                         width, height, flags, 1, 0, .1, .1, .1, 1.0,
                         12, 1, -1, 0, 0, 1)
    (MENU / (name + ".vtf")).write_bytes(header.ljust(80, b"\0") + pixels)
    vmt = ['"UnlitGeneric"', '{', f'\t"$basetexture" "vgui/hl2rpm/menu/{name}"',
           '\t"$vertexcolor" "1"', '\t"$vertexalpha" "1"', '\t"$ignorez" "1"', '\t"$nolod" "1"']
    vmt += ['\t"$translucent" "1"']
    (MENU / (name + ".vmt")).write_text("\n".join(vmt + ["}", ""]), encoding="ascii", newline="\n")


def type_strip(font):
    # The faint type moves behind the logo. Set each letter on
    # its own centre so letterspacing remains constant across the seam.
    width, height = 1024, 128
    text = "RELOCATION"
    face = ImageFont.truetype(str(font), 91)
    mask = Image.new("L", (width, height))
    pen = ImageDraw.Draw(mask)
    for i, letter in enumerate(text):
        x = round((i + .5) * width / len(text))
        pen.text((x, 63), letter, fill=255, font=face, anchor="mm")
    opacity = np.array(mask.filter(ImageFilter.GaussianBlur(7.5)), dtype=np.uint8)
    pixels = np.full((height, width, 4), 255, dtype=np.uint8)
    pixels[:, :, 3] = opacity
    plate("transfer_echo", width, height, pixels.tobytes())


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--font", type=Path, default=Path("C:/Windows/Fonts/bahnschrift.ttf"))
    args = parser.parse_args()
    MENU.mkdir(exist_ok=True, parents=True)
    type_strip(args.font)


if __name__ == "__main__":
    main()
