"""Build a day/night BSP from an existing uncompressed SDK 2013 VRAD bake.

Input is always read-only. Keep the same BSP basename in another directory to
preserve cubemap material paths. The map runs in HL2RPM x64, whose server sets
the two reserved lightstyles after worldspawn (62 ambient, 63 direct sunlight).
The daylight source BSP stays usable in a stock engine. Requires numpy.
"""
from __future__ import annotations

import argparse
from dataclasses import dataclass
import os
from pathlib import Path
import re
import struct
import subprocess
import tempfile

import numpy as np

FACE_BYTES = 56
TEXINFO_BYTES = 72
GAMELUMP, PAK = 35, 40
LIGHT_LIMIT = 0x1000000
ENTITY = re.compile(rb"(?ms)^\{[ \t]*\r?\n.*?^\}[ \t]*\r?\n?")
SKY = re.compile(rb'(?i)"classname"\s*"light_environment"')
TAG = b'"_meridian_lights" "2"'


class BSP:
    """Only final, uncompressed VBSP 20 or 21 files emitted by the SDK."""
    def __init__(self, data: bytes):
        if len(data) < 1036 or data[:4] != b"VBSP" or struct.unpack_from("<I", data, 4)[0] not in (20, 21):
            raise ValueError("Expected Source BSP 20 or 21")
        self.header = data[:1036]
        self.blocks, self.offsets = {}, {}
        intervals = []
        for index in range(64):
            pos, size, version, codec = struct.unpack_from("<4I", data, 8 + 16*index)
            if not size:
                continue
            if codec or pos < 1036 or pos + size > len(data):
                raise ValueError(f"Lump {index} is compressed or out of bounds")
            intervals.append((pos, pos + size))
            self.offsets[index] = pos
            self.blocks[index] = data[pos:pos + size]
        intervals.sort()
        if any(a[1] > b[0] for a, b in zip(intervals, intervals[1:])):
            raise ValueError("Overlapping lumps")
        if 0 not in self.blocks or 6 not in self.blocks or len(self.blocks[6]) % TEXINFO_BYTES:
            raise ValueError("Missing entity or texinfo data")

    def encode(self) -> bytes:
        blob = bytearray(self.header)
        for i in sorted(self.blocks, key=lambda k: (k == PAK, self.offsets[k])):
            blob.extend(b"\0" * (-len(blob) % 4))
            pos = len(blob)
            data = self.blocks[i]
            # Game-lump entries use absolute byte offsets including static props.
            if i == GAMELUMP and pos != self.offsets[i]:
                data = bytearray(data)
                count = struct.unpack_from("<I", data)[0]
                if 4 + count*16 > len(data):
                    raise ValueError("Bad game lump directory")
                for j in range(count):
                    at = 4 + j*16 + 8
                    old, length = struct.unpack_from("<II", data, at)
                    if not old and not length:
                        continue
                    local = old - self.offsets[i]
                    if local < 4 + count*16 or local + length > len(data):
                        raise ValueError("Game lump payload out of bounds")
                    struct.pack_into("<I", data, at, pos + local)
            blob.extend(data)
            struct.pack_into("<II", blob, 8 + 16*i, pos, len(data))
        blob.extend(b"\0" * (-len(blob) % 4))
        return bytes(blob)

    def variant(self, ambient: bool):
        """Alter the temporary copy for VRAD. No geometry, indices or materials change."""
        n = 0
        def transform(match):
            nonlocal n
            entity = match[0]
            if not SKY.search(entity):
                return entity
            n += 1
            if not ambient:
                return b""
            # Keep the authored _ambient and _ambientHDR.
            lines = re.sub(rb'(?im)^[ \t]*"_light(?:HDR)?"\s*"[^"]*"\s*', b'', entity)
            return lines.replace(b"{", b'{\n"_light" "0 0 0 0"\n"_lightHDR" "0 0 0 0"', 1)
        self.blocks[0] = ENTITY.sub(transform, self.blocks[0])
        if not n:
            raise ValueError("No light_environment in the input map")

    def mark(self):
        text = self.blocks[0]
        if b'"_meridian_lights"' in text or not text.startswith(b"{"):
            raise ValueError("Not a fresh VRAD source map")
        if re.search(rb'(?i)"style"\s*"6[23]"', text):
            raise ValueError("Styles 62 and 63 must be free")
        world = ENTITY.match(text)
        mixed = (world and re.search(rb'(?im)^[ \t]*"classname"[ \t]+"worldspawn"[ \t]*\r?$', world[0])
                 and re.search(rb'(?m)^[ \t]*"_meridian_hybrid"[ \t]+"1"[ \t]*\r?$', world[0]))
        if not mixed and re.search(rb'(?i)"classname"\s*"light_deferred(?:_spot)?"', text):
            raise ValueError("This tool expects classic VRAD lights or a mixed-light worldspawn")
        self.blocks[0] = text.replace(b"{", b"{\n" + TAG, 1)

    def layers(self):
        for faces, lighting in ((7, 8), (58, 53)):
            if self.blocks.get(lighting):
                if not self.blocks.get(faces) or len(self.blocks[faces]) % FACE_BYTES:
                    raise ValueError(f"Missing face records in lump {faces}")
                yield faces, lighting


def linear(packed: bytes) -> np.ndarray:
    """RGBExp32 with a signed base-2 exponent. Common intensity scale cancels."""
    src = np.frombuffer(packed, dtype=np.uint8).reshape(-1, 4)
    return np.ldexp(src[:, :3].astype(np.float64), src[:, 3:].view(np.int8))


def pack(rgb: np.ndarray) -> bytes:
    if not np.isfinite(rgb).all():
        raise ValueError("Non-finite light sample")
    rgb = np.maximum(0, rgb)
    peak = rgb.max(axis=1)
    exp = np.clip(np.frexp(peak)[1] - 8, -128, 127)
    exp[peak == 0] = 0
    buf = np.empty((len(rgb), 4), np.uint8)
    buf[:, :3] = np.rint(np.ldexp(rgb, -exp[:, None])).clip(0, 255)
    buf[:, 3] = exp.astype(np.int8).view(np.uint8)
    return buf.tobytes()


@dataclass
class Face:
    count: int
    styles: list
    offset: int
    total: int

    def layer(self, lights: bytes, style: int) -> bytes:
        if style not in self.styles:
            return bytes(4 * (self.count + 1))
        k = self.styles.index(style)
        start = self.offset + 4 * self.count * k
        # dface_AvgLightColor in utils/common/bsplib.h. Average luxels
        # immediately precede lightofs in reverse lightstyle order.
        avg = self.offset - 4*(k + 1)
        return lights[avg:avg + 4] + lights[start:start + 4*self.count]


def face_info(face: bytes, texinfo: bytes, light_size: int, *, derived=False) -> Face:
    offset = struct.unpack_from("<i", face, 20)[0]
    styles = list(face[16:20].rstrip(b"\xff")) if offset >= 0 else []
    if not styles:
        return Face(0, [], -1, 0)
    if 255 in styles or len(styles) != len(set(styles)) or (not derived and set(styles) & {62, 63}):
        raise ValueError(f"Invalid or reserved light styles {styles}")
    index = struct.unpack_from("<h", face, 10)[0]
    if not 0 <= index < len(texinfo) // TEXINFO_BYTES:
        raise ValueError("Invalid texinfo index")
    flags = struct.unpack_from("<i", texinfo, index*TEXINFO_BYTES + 64)[0]
    w, h = struct.unpack_from("<ii", face, 36)
    if min(w, h) < 0 or max(w, h) > 512:
        raise ValueError(f"Invalid lightmap size {w} {h}")
    count = (w + 1) * (h + 1) * (4 if flags & 0x800 else 1)
    if offset % 4 or offset < 4*len(styles) or offset + 4*count*len(styles) > light_size:
        raise ValueError("Invalid lightmap address")
    return Face(count, styles, offset, 4*(count+1)*len(styles))


def combine(day: BSP, lamps: BSP, ambient: BSP | None) -> list[dict]:
    """Compose style zero from the actual lamps. Preserve every switchable
    style from the full solution, including its average and all bump samples.
    """
    sources = [day, lamps] + ([ambient] if ambient else [])
    if any(s.blocks[6] != day.blocks[6] for s in sources):
        raise ValueError("Texinfo changed across bakes")
    sets = list(day.layers())
    if not sets or any(list(s.layers()) != sets for s in sources):
        raise ValueError("Incompatible LDR/HDR output")
    day.mark()
    results = []
    for fi, li in sets:
        ff = [s.blocks[fi] for s in sources]
        ll = [s.blocks[li] for s in sources]
        if any(len(faces) != len(ff[0]) for faces in ff):
            raise ValueError("BSP topology changed")
        faces, lights = bytearray(ff[0]), bytearray()
        stats = dict(layer="ldr" if fi == 7 else "hdr", faces=0, split=0, ambient=0, full=0)
        for start in range(0, len(faces), FACE_BYTES):
            records = [faceset[start:start+FACE_BYTES] for faceset in ff]
            if any(f[:16] != records[0][:16] or f[28:44] != records[0][28:44] for f in records):
                raise ValueError(f"Face {start//FACE_BYTES} geometry mismatch")
            info = [face_info(face, day.blocks[6], len(light)) for face, light in zip(records, ll)]
            ref = info[0]
            if ref.offset < 0:
                continue
            if any(entry.count not in (0, ref.count) for entry in info):
                raise ValueError("Incompatible luxel dimensions")
            stats["faces"] += 1
            layers = {style: ref.layer(ll[0], style) for style in ref.styles}
            if 0 in layers:
                samples = [linear(entry.layer(light, 0)) if entry.count else
                           np.zeros((ref.count + 1, 3)) for entry, light in zip(info, ll)]
                original = samples[0]
                base = np.minimum(original, samples[1])
                delta = original - base
                if (delta > 0.35).any():
                    if len(layers) == 4:
                        stats["full"] += 1
                    else:
                        layers[0] = pack(base)
                        if ambient and len(layers) <= 2:
                            indirect = np.clip(samples[2] - base, 0.0, delta)
                            if (indirect > 0.35).any():
                                layers[62] = pack(indirect)
                                stats["ambient"] += 1
                                delta -= indirect
                        layers[63] = pack(delta)
                        stats["split"] += 1
            faces[start+16:start+20] = bytes(layers).ljust(4, b"\xff")
            ordered = list(layers.values())
            lights.extend(b"".join(data[:4] for data in reversed(ordered)))
            struct.pack_into("<i", faces, start + 20, len(lights))
            lights.extend(b"".join(data[4:] for data in ordered))
        if len(lights) > LIGHT_LIMIT:
            raise ValueError(f"{stats['layer']} lighting {len(lights)} exceeds {LIGHT_LIMIT}. "
                             "Increase lightmap scale on large distant surfaces or use --compact.")
        stats.update(bytes=len(lights), original_bytes=len(ll[0]))
        day.blocks[fi] = bytes(faces)
        day.blocks[li] = bytes(lights)
        results.append(stats)
    return results


def verify(day: BSP, check: BSP):
    if TAG not in check.blocks[0] or day.blocks.get(PAK) != check.blocks.get(PAK):
        raise ValueError("Failed BSP verification")
    for fi, li in check.layers():
        faces = check.blocks[fi]
        size = len(check.blocks[li])
        used = 0
        for start in range(0, len(faces), FACE_BYTES):
            info = face_info(faces[start:start+FACE_BYTES], check.blocks[6], size, derived=True)
            if not info.total:
                continue
            if info.offset != used + 4 * len(info.styles):
                raise ValueError("Packed lightstyles are not contiguous")
            used += info.total
        if used != size:
            raise ValueError("Unused lightmap data")


def compile_variant(args, source, ambient, work, logs):
    tag = "ambient" if ambient else "lamps"
    stage = work / tag
    stage.mkdir()
    target = stage / args.input.name
    bsp = BSP(source)
    bsp.variant(ambient)
    target.write_bytes(bsp.encode())
    vrad = args.sdk.resolve() / "bin" / "x64" / "vrad.exe"
    game = str(args.game.resolve())
    if not vrad.is_file() or not (args.game / "gameinfo.txt").is_file():
        raise FileNotFoundError("Missing SDK VRAD or gameinfo.txt")
    mode = {1: "-ldr", 2: "-hdr", 3: "-both"}[sum(1 if li == 8 else 2 for fi, li in bsp.layers())]
    cmd = [str(vrad), "-game", game, "-threads", str(args.threads), mode, "-bounce", str(args.bounce),
           *args.vrad_arg, str(target)]
    log = logs / f"{target.stem}.{tag}.txt"
    with log.open("wb") as file:
        run = subprocess.run(cmd, cwd=vrad.parent, env=dict(os.environ, VPROJECT=game),
                             stdout=file, stderr=subprocess.STDOUT)
    if run.returncode or b"FinalLightFace" not in log.read_bytes():
        raise RuntimeError(f"VRAD failed in {tag} pass. See {log}")
    return BSP(target.read_bytes())


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("input", type=Path, help="Compiled daytime BSP with full VRAD lighting")
    parser.add_argument("--out", type=Path, required=True, help="Separate output directory")
    parser.add_argument("--game", type=Path, required=True)
    parser.add_argument("--sdk", type=Path, required=True)
    parser.add_argument("--bounce", type=int, default=8)
    parser.add_argument("--threads", type=int, default=3)
    parser.add_argument("--vrad-arg", action="append", default=[], help="E.g. --vrad-arg=-StaticPropLighting")
    parser.add_argument("--compact", action="store_true", help="Bake two layers, no separate diffuse sky layer")
    parser.add_argument("--replace", action="store_true", help="Replace an existing derived map, never the input")
    args = parser.parse_args()
    dest = args.out / args.input.name
    if args.input.suffix.lower() != ".bsp" or dest.resolve() == args.input.resolve():
        parser.error("Expected a .bsp in a different directory")
    if not (1 <= args.threads <= 64 and 0 <= args.bounce <= 100):
        parser.error("Invalid thread or bounce count")
    if dest.exists() and not args.replace:
        raise FileExistsError(dest)
    source = args.input.read_bytes()
    day = BSP(source)
    args.out.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory(dir=args.out.resolve()) as tmp:
        work = Path(tmp)
        lamps = compile_variant(args, source, False, work, args.out)
        ambient = None if args.compact else compile_variant(args, source, True, work, args.out)
        for result in combine(day, lamps, ambient):
            print(result)
        final = day.encode()
        check = BSP(final)
        verify(day, check)
        stage = work / dest.name
        stage.write_bytes(final)
        if not args.replace and dest.exists():
            raise FileExistsError(dest)
        stage.replace(dest)
    print(dest)


if __name__ == "__main__":
    main()
