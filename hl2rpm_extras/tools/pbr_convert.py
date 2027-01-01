"""Offline PBR Asset Delighting, Material Segmentation, MRAO & Normal Generator for HL2RPM.

Converts legacy Half-Life 2 / Episode 2 / Source 1 diffuse VTF textures (both world brushes
and character/vehicle/prop/weapon models) into calibrated PBR texture sets loaded automatically
by HL2RPM's deferred renderer (`materialsystem_passthru.cpp`, `r_deferred_pbr_auto_assets 1`):

  materials/pbr/<relpath>_delit.vtf  -> Delit, physically calibrated sRGB albedo ($hdtexture)
  materials/pbr/<relpath>_mrao.vtf   -> Linear packed PBR map ($mraotexture):
                                          R = Material Cavity / AO
                                          G = Perceptual Roughness
                                          B = Metalness (with rust/rubber/leather/hardware masks)
  materials/pbr/<relpath>_normal.vtf -> Multi-scale DirectX (-X, -Y) tangent-space normal map ($bumpmap)

Usage:
  python pbr_convert.py --normal brick/brickwall003a models/combine_apc/combine_apc01
  python pbr_convert.py --bsp E:/Steam/steamapps/sourcemods/hl2rpm/maps/gfx_showcase.bsp --models --normal
  python pbr_convert.py --prefix models/humans/group01/ models/police/ --normal
"""
import argparse
import csv
import tempfile
from concurrent.futures import FIRST_COMPLETED, ThreadPoolExecutor, wait
import os
import re
import struct
import sys

import numpy as np
from PIL import Image

TOOLS_DIR = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.join(TOOLS_DIR, "pom"))
import vtf  # noqa: E402

DEFAULT_REF = r"E:\SourceModding\UsefulStuff\Source sdk 2013 HL2 unpacked vpk"
DEFAULT_MOD = r"E:\Steam\steamapps\sourcemods\hl2rpm"
DEFAULT_STEAM_COMMON = r"E:\Steam\steamapps\common"
GAMES = ["ep2", "episodic", "hl2", "lostcoast"]


class AssetSource:
    """Unified file resolver across mod loose files, mapbase, unpacked dirs, and Valve VPK archives."""

    def __init__(self, mod_dir, ref_dir=None, steam_common=DEFAULT_STEAM_COMMON):
        self.mod_dir = mod_dir
        self.search_dirs = [mod_dir]
        custom_dir = os.path.join(mod_dir, "custom")
        if os.path.isdir(custom_dir):
            for entry in sorted(os.listdir(custom_dir)):
                p = os.path.join(custom_dir, entry)
                if os.path.isdir(p):
                    self.search_dirs.append(p)
        # Sibling mapbase loose dirs
        sourcemods = os.path.dirname(os.path.abspath(mod_dir))
        for mb in ("mapbase_episodic", "mapbase_hl2", os.path.join("mapbase_shared", "shared_misc")):
            p = os.path.join(sourcemods, mb)
            if os.path.isdir(p):
                self.search_dirs.append(p)
        if ref_dir and os.path.isdir(ref_dir):
            for g in GAMES:
                p = os.path.join(ref_dir, g)
                if os.path.isdir(p):
                    self.search_dirs.append(p)

        # Index mod/mapbase/HL2/EP2/SDK 2013 VPKs lazily
        self.vpk_paths = []
        mb_shared = os.path.join(sourcemods, "mapbase_shared")
        if os.path.isdir(mb_shared):
            for fn in sorted(os.listdir(mb_shared)):
                if fn.lower().endswith("_dir.vpk") or fn.lower() == "shared_content_v7_0.vpk" or fn.lower() == "shared_content.vpk":
                    self.vpk_paths.append(os.path.join(mb_shared, fn))
        for game_root in ("Half-Life 2", "Source SDK Base 2013 Singleplayer"):
            for sub in GAMES:
                d = os.path.join(steam_common, game_root, sub)
                if os.path.isdir(d):
                    for fn in sorted(os.listdir(d)):
                        low = fn.lower()
                        if low.endswith("_dir.vpk") and any(k in low for k in ("textures", "misc", "pak")):
                            if "_sound_" not in low:
                                self.vpk_paths.append(os.path.join(d, fn))
        self._vpk_cache = None

    def _ensure_vpks(self):
        if self._vpk_cache is not None:
            return
        self._vpk_cache = []
        for vp in self.vpk_paths:
            try:
                entries = {}
                with open(vp, "rb") as f:
                    sig, ver, tree = struct.unpack("<III", f.read(12))
                    if sig != 0x55AA1234:
                        continue
                    if ver == 2:
                        f.read(16)
                    header = f.tell()

                    def _cstr():
                        b = bytearray()
                        while True:
                            c = f.read(1)
                            if not c or c == b"\0":
                                return b.decode("latin-1")
                            b += c

                    while True:
                        ext = _cstr()
                        if not ext:
                            break
                        while True:
                            d = _cstr()
                            if not d:
                                break
                            while True:
                                name = _cstr()
                                if not name:
                                    break
                                _crc, preload, arch, off, length, _term = struct.unpack("<IHHIIH", f.read(18))
                                pre = f.read(preload)
                                full = (d.strip() + "/" if d.strip() else "") + name + "." + ext
                                entries[full.lower()] = (arch, off, length, pre)
                    data_start = header + tree
                self._vpk_cache.append((vp, entries, data_start))
            except OSError:
                continue

    def list_matching(self, prefix_rel, ext=".vmt"):
        """List all matching relative paths across search_dirs and VPKs."""
        pref = prefix_rel.replace("\\", "/").lstrip("/").lower()
        ext_l = ext.lower()
        found = set()
        for root in self.search_dirs:
            base = os.path.join(root, pref.replace("/", os.sep))
            if os.path.isdir(base):
                for dp, _, fns in os.walk(base):
                    for fn in fns:
                        if fn.lower().endswith(ext_l):
                            rel = os.path.relpath(os.path.join(dp, fn), root).replace("\\", "/").lower()
                            found.add(rel)
        self._ensure_vpks()
        for _vp, entries, _ in self._vpk_cache:
            for k in entries:
                if k.startswith(pref) and k.endswith(ext_l):
                    found.add(k)
        return sorted(found)

    def read_bytes(self, rel_path):
        rel_norm = rel_path.replace("\\", "/").lstrip("/")
        for root in self.search_dirs:
            full = os.path.join(root, rel_norm)
            if os.path.isfile(full):
                with open(full, "rb") as f:
                    return f.read()
        self._ensure_vpks()
        key = rel_norm.lower()
        for vp, entries, data_start in self._vpk_cache:
            if key in entries:
                arch, off, length, pre = entries[key]
                if arch == 0x7FFF:
                    with open(vp, "rb") as f:
                        f.seek(data_start + off)
                        return pre + f.read(length)
                base = vp[:-len("_dir.vpk")]
                arch_path = f"{base}_{arch:03d}.vpk"
                if os.path.isfile(arch_path):
                    with open(arch_path, "rb") as f:
                        f.seek(off)
                        return pre + f.read(length)
        return None


def decode_vtf_bytes(d, max_size=1024):
    """Decode VTF bytes directly (works from both loose files and VPK archives)."""
    assert d[:4] == b"VTF\0", "Not a VTF file"
    _major, minor, hsize = struct.unpack_from("<III", d, 4)
    w, h, flags, frames, _first = struct.unpack_from("<HHIHH", d, 16)
    fmt_id, = struct.unpack_from("<i", d, 52)
    mips = d[56]
    lfmt, lw, lh = struct.unpack_from("<iBB", d, 57)
    depth = struct.unpack_from("<H", d, 63)[0] if minor >= 2 else 1
    fmt = vtf.FMT.get(fmt_id)
    if fmt is None:
        raise ValueError(f"Unsupported VTF format {fmt_id}")
    faces = 6 if (flags & 0x4000) else 1
    off = hsize
    if minor >= 3:
        nres, = struct.unpack_from("<I", d, 68)
        for i in range(nres):
            tag, _fl, val = struct.unpack_from("<3sBI", d, 80 + i * 8)
            if tag == b"\x30\0\0":
                off = val
    else:
        lfmt_name = vtf.FMT.get(lfmt)
        if lfmt_name and lw and lh:
            off += vtf.size_of(lfmt_name, lw, lh)
    sizes = []
    for m in range(mips - 1, -1, -1):
        mw, mh = max(1, w >> m), max(1, h >> m)
        sizes.append((m, mw, mh, vtf.size_of(fmt, mw, mh) * frames * faces * depth))
    pick = None
    pos = off
    for _m, mw, mh, sz in sizes:
        if max(mw, mh) <= max_size or pick is None:
            pick = (pos, mw, mh)
        pos += sz
    pos, mw, mh = pick
    return vtf.decode(d[pos:pos + vtf.size_of(fmt, mw, mh)], mw, mh, fmt), fmt, (w, h)


def srgb_to_lin(x):
    x = np.clip(x / 255.0, 0.0, 1.0)
    return np.where(x <= 0.04045, x / 12.92, ((x + 0.055) / 1.055) ** 2.4)


def lin_to_srgb(x):
    x = np.clip(x, 0.0, 1.0)
    return np.where(x <= 0.0031308, x * 12.92, 1.055 * np.power(x, 1.0 / 2.4) - 0.055) * 255.0


def gaussian_2d(arr_2d, sigma, wrap=True):
    """Exact float32 Gaussian blur: circular FFT for tiling brushes, reflect-padded FFT for models."""
    if sigma <= 0.05:
        return arr_2d.astype(np.float32)
    h, w = arr_2d.shape
    if not wrap:
        pad = min(int(np.ceil(sigma * 3.0)), max(h, w) - 1)
        if pad > 0:
            padded = np.pad(arr_2d.astype(np.float32), ((pad, pad), (pad, pad)), mode="reflect")
            ph, pw = padded.shape
            fy = np.fft.fftfreq(ph).astype(np.float32)
            fx = np.fft.rfftfreq(pw).astype(np.float32)
            g2 = np.exp(-2.0 * (np.pi * float(sigma)) ** 2 * (fy[:, None] ** 2 + fx[None, :] ** 2))
            out = np.fft.irfft2(np.fft.rfft2(padded) * g2, s=(ph, pw))
            return out[pad:pad + h, pad:pad + w].astype(np.float32)
    fy = np.fft.fftfreq(h).astype(np.float32)
    fx = np.fft.rfftfreq(w).astype(np.float32)
    g2 = np.exp(-2.0 * (np.pi * float(sigma)) ** 2 * (fy[:, None] ** 2 + fx[None, :] ** 2))
    out = np.fft.irfft2(np.fft.rfft2(arr_2d.astype(np.float32)) * g2, s=(h, w))
    return out.astype(np.float32)


def scharr_xy(arr, wrap=True):
    """Scharr 3x3 derivatives: dx = right - left (+u), dy = bottom - top (+v)."""
    if wrap:
        p = np.pad(arr, 1, mode="wrap")
    else:
        p = np.pad(arr, 1, mode="edge")
    tl, tc, tr = p[:-2, :-2], p[:-2, 1:-1], p[:-2, 2:]
    ml, _c, mr = p[1:-1, :-2], p[1:-1, 1:-1], p[1:-1, 2:]
    bl, bc, br = p[2:, :-2], p[2:, 1:-1], p[2:, 2:]
    dx = (3.0 * tr + 10.0 * mr + 3.0 * br - 3.0 * tl - 10.0 * ml - 3.0 * bl) * (1.0 / 32.0)
    dy = (3.0 * bl + 10.0 * bc + 3.0 * br - 3.0 * tl - 10.0 * tc - 3.0 * tr) * (1.0 / 32.0)
    return dx, dy


def build_multiscale_normal(height, wrap=True, strength=2.8, fine_w=0.48, mid_w=0.35, broad_w=0.17):
    """Multi-scale DirectX (-dx, -dy, +1) tangent-space normal map matching Source Engine VTFs."""
    h_fine = gaussian_2d(height, 0.55, wrap=wrap)
    h_mid = gaussian_2d(height, 1.75, wrap=wrap)
    h_broad = gaussian_2d(height, 4.20, wrap=wrap)

    dx1, dy1 = scharr_xy(h_fine, wrap=wrap)
    dx2, dy2 = scharr_xy(h_mid, wrap=wrap)
    dx3, dy3 = scharr_xy(h_broad, wrap=wrap)

    dx = dx1 * fine_w + dx2 * mid_w + dx3 * broad_w
    dy = dy1 * fine_w + dy2 * mid_w + dy3 * broad_w

    # Verified empirically against Valve HL2 brick/wood/weapon/pipe normal VTFs: DirectX (-dx, -dy, 1)
    nx = -dx * strength
    ny = -dy * strength
    nz = np.ones_like(dx)
    inv_len = 1.0 / np.sqrt(nx * nx + ny * ny + nz * nz + 1e-12)
    h, w = height.shape
    return np.stack([
        np.clip(np.rint((nx * inv_len * 0.5 + 0.5) * 255.0), 0, 255).astype(np.uint8),
        np.clip(np.rint((ny * inv_len * 0.5 + 0.5) * 255.0), 0, 255).astype(np.uint8),
        np.clip(np.rint((nz * inv_len * 0.5 + 0.5) * 255.0), 0, 255).astype(np.uint8),
        np.full((h, w), 255, np.uint8),
    ], axis=-1)


def _to565(c):
    c = np.clip(np.rint(c), 0, 255).astype(np.int32)
    return ((c[..., 0] >> 3) << 11) | ((c[..., 1] >> 2) << 5) | (c[..., 2] >> 3)


def _from565(v):
    r = ((v >> 11) & 31) * 255 // 31
    g = ((v >> 5) & 63) * 255 // 63
    b = (v & 31) * 255 // 31
    return np.stack([r, g, b], -1).astype(np.float32)


def _encode_dxt1_colors(blocks):
    n = blocks.shape[0]
    mean = blocks.mean(axis=1, keepdims=True)
    centered = blocks - mean
    cov = np.einsum("nki,nkj->nij", centered, centered)
    axis = np.ones((n, 3), np.float32)
    for _ in range(6):
        axis = np.einsum("nij,nj->ni", cov, axis)
        norm = np.linalg.norm(axis, axis=1, keepdims=True)
        axis = np.where(norm > 1e-6, axis / np.maximum(norm, 1e-6), np.float32(0.57735))
    proj = np.einsum("nki,ni->nk", centered, axis)
    lo = mean[:, 0] + axis * proj.min(axis=1, keepdims=True)
    hi = mean[:, 0] + axis * proj.max(axis=1, keepdims=True)
    c0, c1 = _to565(hi), _to565(lo)
    swap = c0 < c1
    c0, c1 = np.where(swap, c1, c0), np.where(swap, c0, c1)
    p0, p1 = _from565(c0), _from565(c1)
    pal = np.stack([p0, p1, (2 * p0 + p1) / 3, (p0 + 2 * p1) / 3], 1)
    d = ((blocks[:, :, None, :] - pal[:, None, :, :]) ** 2).sum(-1)
    idx = d.argmin(-1).astype(np.uint32)
    idx[c0 == c1] = 0
    bits = np.zeros(n, np.uint32)
    for i in range(16):
        bits |= idx[:, i] << np.uint32(2 * i)
    out = np.zeros((n, 8), np.uint8)
    out[:, 0] = c0 & 255
    out[:, 1] = c0 >> 8
    out[:, 2] = c1 & 255
    out[:, 3] = c1 >> 8
    for i in range(4):
        out[:, 4 + i] = (bits >> np.uint32(8 * i)) & 255
    return out


def _encode_dxt5_alpha(alpha):
    n = alpha.shape[0]
    a0 = np.clip(np.rint(alpha.max(1)), 0, 255).astype(np.int32)
    a1 = np.clip(np.rint(alpha.min(1)), 0, 255).astype(np.int32)
    flat = a0 == a1
    a0 = np.where(flat & (a0 < 255), a0 + 1, a0)
    a1 = np.where(flat & (a0 >= 255), a1 - 1, a1).clip(0, 255)
    vals = np.stack([a0, a1] + [((7 - k) * a0 + k * a1) / 7.0 for k in range(1, 7)], 1)
    idx = np.abs(alpha[:, :, None] - vals[:, None, :]).argmin(-1).astype(np.uint64)
    bits = np.zeros(n, np.uint64)
    for i in range(16):
        bits |= idx[:, i] << np.uint64(3 * i)
    out = np.zeros((n, 8), np.uint8)
    out[:, 0] = a0
    out[:, 1] = a1
    for i in range(6):
        out[:, 2 + i] = ((bits >> np.uint64(8 * i)) & np.uint64(255)).astype(np.uint8)
    return out


def _encode_dxt(img, with_alpha):
    h, w = img.shape[:2]
    ph, pw = max(4, (h + 3) // 4 * 4), max(4, (w + 3) // 4 * 4)
    if (ph, pw) != (h, w):
        img = np.pad(img, ((0, ph - h), (0, pw - w), (0, 0)), mode="edge")
    blocks = img.astype(np.float32).reshape(ph // 4, 4, pw // 4, 4, img.shape[2]).transpose(0, 2, 1, 3, 4).reshape(-1, 16, img.shape[2])
    col = _encode_dxt1_colors(blocks[:, :, :3])
    if not with_alpha:
        return col.tobytes()
    alp = _encode_dxt5_alpha(blocks[:, :, 3])
    return np.concatenate([alp, col], 1).tobytes()


def write_vtf(path, rgba_u8, is_srgb=True, with_alpha=False, is_normal=False, flags=0):
    """Write VTF 7.2 DXT1/DXT5 with linear mip chain (and unit-vector re-normalization for normal maps)."""
    h, w = rgba_u8.shape[:2]
    levels = [rgba_u8]
    cur = rgba_u8.astype(np.float32)
    while cur.shape[0] > 1 or cur.shape[1] > 1:
        ch, cw = cur.shape[:2]
        nh, nw = max(1, ch // 2), max(1, cw // 2)
        if is_srgb:
            work = np.concatenate([srgb_to_lin(cur[..., :3]), cur[..., 3:] / 255.0], -1)
        elif is_normal:
            nvec = (cur[..., :3] / 255.0) * 2.0 - 1.0
            work = np.concatenate([nvec, cur[..., 3:] / 255.0], -1)
        else:
            work = cur / 255.0
        if ch > 1 and cw > 1:
            work = work.reshape(nh, 2, nw, 2, 4).mean((1, 3))
        elif ch > 1:
            work = work.reshape(nh, 2, 1, 4).mean(1)
        else:
            work = work.reshape(1, nw, 2, 4).mean(2)
        if is_srgb:
            cur = np.concatenate([lin_to_srgb(work[..., :3]), work[..., 3:] * 255.0], -1)
        elif is_normal:
            nv = work[..., :3]
            nlen = np.sqrt(np.maximum((nv * nv).sum(-1, keepdims=True), 1e-8))
            nv = nv / nlen
            cur = np.concatenate([(nv * 0.5 + 0.5) * 255.0, work[..., 3:] * 255.0], -1)
        else:
            cur = work * 255.0
        levels.append(np.clip(np.rint(cur), 0, 255).astype(np.uint8))

    out_flags = (flags & ~(0x1000 | 0x2000 | 0x100)) | (0x2000 if with_alpha else 0)
    if is_normal:
        out_flags |= 0x0080  # TEXTUREFLAGS_NORMAL
    if is_srgb:
        out_flags |= 0x0040  # TEXTUREFLAGS_SRGB
    else:
        out_flags &= ~0x0040
    fmt = 15 if with_alpha else 13  # DXT5 / DXT1
    ref_rgb = (srgb_to_lin(rgba_u8[..., :3].astype(np.float32)) if is_srgb else rgba_u8[..., :3].astype(np.float32) / 255.0).reshape(-1, 3).mean(0)
    thumb = np.array(Image.fromarray(levels[0][..., :3]).resize((16, 16), Image.BOX))

    header = struct.pack("<4sIII", b"VTF\0", 7, 2, 80)
    header += struct.pack("<HHIHH", w, h, out_flags, 1, 0)
    header += b"\0" * 4
    header += struct.pack("<3f", *ref_rgb)
    header += b"\0" * 4
    header += struct.pack("<f", 1.0)
    header += struct.pack("<iBiBB", fmt, len(levels), 13, 16, 16)
    header += struct.pack("<H", 1)
    header += b"\0" * (80 - len(header))

    body = _encode_dxt(np.concatenate([thumb, np.full((16, 16, 1), 255, np.uint8)], -1), False)
    for lv in reversed(levels):
        body += _encode_dxt(lv, with_alpha)

    os.makedirs(os.path.dirname(os.path.abspath(path)), exist_ok=True)
    # Leave the last complete file usable if compression or a write is interrupted.
    fd, tmp = tempfile.mkstemp(dir=os.path.dirname(os.path.abspath(path)), suffix=".vtf.tmp")
    try:
        with os.fdopen(fd, "wb") as f:
            f.write(header + body)
        os.replace(tmp, path)
    finally:
        if os.path.exists(tmp):
            os.unlink(tmp)


# ---------------------------------------------------------------------------
# Category-Aware PBR Material Classification & Per-Pixel Segmentation
# ---------------------------------------------------------------------------
CHAR_FOLDERS = (
    "models/humans/", "models/citizens", "models/rebels", "models/alyx", "models/barney",
    "models/kleiner", "models/eli", "models/mossman", "models/breen", "models/magnusson",
    "models/monk", "models/gman", "models/odessa", "models/player", "models/characters/",
    "models/lostcoast/fisherman", "models/weapons/v_hand", "models/weapons/c_arms",
)
COMBINE_UNIT_FOLDERS = (
    "models/police/", "models/metrocop", "models/combine_soldier", "models/combine_super_soldier",
    "models/combine_guard", "models/conceptbine",
)
VEHICLE_KEYS = (
    "combine_apc", "models/buggy", "models/vehicle", "models/vehicles", "models/airboat",
    "models/props_vehicles", "models/dog", "models/combine_strider", "models/combine_gunship",
    "models/combine_dropship", "models/combine_helicopter", "jalopy", "musclecar",
)


def classify_category(mat_name):
    low = mat_name.replace("\\", "/").lower()
    leaf = low.rsplit("/", 1)[-1]
    is_model = low.startswith("models/") or "/models/" in low

    # 1. Character skins / eyes / hair / clothing
    if any(low.startswith(f) or f in low for f in CHAR_FOLDERS):
        if "eyeball" in leaf or "glass" in leaf:
            return "glass", is_model
        if "teeth" in leaf or "mouth" in leaf:
            return "skin", is_model
        if "faceandhair" in leaf:
            return "skin", is_model
        if any(k in leaf for k in ("face", "cylmap", "head", "skin", "eli_tex", "hand")) and "hair" not in leaf and "glove" not in leaf:
            return "skin", is_model
        if "hair" in leaf:
            return "hair", is_model
        return "character_clothes", is_model

    # 2. Combine tactical units (Metrocops, Soldiers, Elites) — check Barney's face/mouth first!
    if any(low.startswith(f) or f in low for f in COMBINE_UNIT_FOLDERS):
        if any(k in leaf for k in ("face", "mouth", "teeth", "skin")):
            return "skin", is_model
        if any(k in leaf for k in ("eyeball", "pupil", "glint", "glass")):
            return "glass", is_model
        return "combine_unit", is_model

    # 3. Vehicles & heavy combine machinery
    if any(k in low for k in VEHICLE_KEYS):
        if "glass" in leaf or "window" in leaf or "windshield" in leaf:
            return "glass", is_model
        if "tire" in leaf or "wheel" in leaf:
            return "vehicle_tire", is_model
        return "vehicle_metal", is_model

    # 4. Weapons
    if "models/weapons/" in low or low.startswith("weapons/"):
        if "wood" in leaf:
            return "wood_finished", is_model
        return "weapon", is_model

    # 5. Specific surface classes (brushes & props)
    if any(k in low for k in ("chrome", "mirror")):
        return "bare_metal", is_model
    if any(k in low for k in ("glass", "window")) and not any(k in low for k in ("building_template", "courtyard_template", "facade")):
        return "glass", is_model
    if any(k in low for k in ("marble", "porcelain")):
        return "marble", is_model
    # Source's tileroof series is weathered clay, not glazed wall tile.
    # Match the texture leaf, not a possible parent folder or a metal vent.
    if re.fullmatch(r"(?:tileroof\d{3}[a-z]?|colmap-tileroof_\d+k)", leaf):
        return "roof_tile", is_model
    if not is_model and re.fullmatch(r"tilefloor\d{3}[a-z]?", leaf):
        return "floor_tile", False
    if any(k in low for k in ("tile", "ceramic", "lino")):
        return "tile", is_model
    if any(k in low for k in ("oil_drum", "oildrum", "barrel", "canister", "dumpster", "locker", "fridge", "cabinet")):
        return "painted_metal", is_model
    if any(k in low for k in ("steel", "copper", "brass", "alumin", "pipe", "grate", "vent", "girder", "chain", "manhack", "rollermine")):
        return "bare_metal", is_model
    if any(k in low for k in ("rust", "corrugated")):
        return "rusty_metal", is_model
    if any(k in low for k in ("combine",)):
        return "combine_metal", is_model
    if any(k in low for k in ("metal", "iron", "tin", "door")):
        return "painted_metal", is_model
    if any(k in low for k in ("wood", "plank", "crate", "plywood", "board", "furniture", "table", "chair", "shelf", "desk")):
        return "wood", is_model
    if any(k in low for k in ("brick", "cobble", "stone", "rock", "cliff")):
        return "masonry_rough", is_model
    if any(k in low for k in ("building_template", "courtyard_template", "storefront", "budapest", "facade")):
        return "facade", is_model
    if any(k in low for k in ("concrete", "cement", "plaster", "stucco", "wall", "floor", "ceiling")):
        return "concrete", is_model
    if any(k in low for k in ("asphalt", "road", "pavement", "sidewalk", "street")):
        return "asphalt", is_model
    if any(k in low for k in ("dirt", "mud", "sand", "gravel", "ground", "grass", "soil", "rubble")):
        return "ground", is_model
    if any(k in low for k in ("cloth", "fabric", "carpet", "curtain", "mattress", "sofa", "couch", "bed")):
        return "cloth", is_model
    if any(k in low for k in ("plastic", "vinyl", "monitor", "computer", "console", "tv", "radio", "vending")):
        return "plastic", is_model
    if any(k in low for k in ("rubber", "tire")):
        return "rubber", is_model

    return ("prop_default" if is_model else "concrete"), is_model


def delight_and_generate_pbr(rgba_u8, mat_name, delit_override=None, *, legacy_floor=False):
    """Category-aware PBR synthesizer -> (delit_rgba_u8, mrao_rgba_u8, normal_rgba_u8)."""
    cat, is_model = classify_category(mat_name)
    # Reproduce the previous generator when checking a locally installed map.
    if legacy_floor and cat == "floor_tile":
        cat = "tile"
    wrap = not is_model

    h, w = rgba_u8.shape[:2]
    lin = srgb_to_lin(rgba_u8[..., :3].astype(np.float32))
    alpha = rgba_u8[..., 3:4]
    lum = np.clip(lin[..., 0] * 0.2126 + lin[..., 1] * 0.7152 + lin[..., 2] * 0.0722, 1e-4, 1.0)
    percep = np.sqrt(lum)  # perceptual brightness [0..1] for better dark-region material segmentation

    # Color metrics for per-pixel material segmentation
    max_c = np.maximum(np.maximum(lin[..., 0], lin[..., 1]), lin[..., 2])
    min_c = np.minimum(np.minimum(lin[..., 0], lin[..., 1]), lin[..., 2])
    sat = (max_c - min_c) / np.maximum(max_c, 0.015)
    warmth = (lin[..., 0] - lin[..., 2]) / np.maximum(max_c, 0.015)
    rust_mask = np.clip((warmth - 0.14) * sat * 3.0, 0.0, 1.0)

    # Multi-scale illumination & local micro-texture statistics
    sigma_macro = max(12.0, min(w, h) / 6.5)
    sigma_mid = max(2.8, min(w, h) / 34.0)
    illum_macro = np.maximum(gaussian_2d(lum, sigma_macro, wrap=wrap), 0.012)
    illum_mid = np.maximum(gaussian_2d(lum, sigma_mid, wrap=wrap), 0.012)
    local_ratio = np.clip(lum / illum_mid, 0.18, 1.65)

    dx_f, dy_f = scharr_xy(percep, wrap=wrap)
    grad = np.clip(np.sqrt(dx_f * dx_f + dy_f * dy_f) * 4.5, 0.0, 1.0)
    local_tex = gaussian_2d(grad, 2.2, wrap=wrap)  # high = textured fabric/concrete/rust, low = smooth leather/paint/glass

    # --- Per-category synthesis parameters ---
    delit_map = {
        "skin": 0.14, "hair": 0.16, "character_clothes": 0.22, "combine_unit": 0.26,
        "vehicle_metal": 0.34, "vehicle_tire": 0.28, "weapon": 0.32,
        "bare_metal": 0.36, "combine_metal": 0.36, "painted_metal": 0.38, "rusty_metal": 0.42,
        "glass": 0.12, "marble": 0.28, "tile": 0.38, "wood": 0.42, "wood_finished": 0.34,
        "floor_tile": 0.38, "roof_tile": 0.38, "masonry_rough": 0.48, "facade": 0.38, "concrete": 0.46, "asphalt": 0.44,
        "ground": 0.40, "cloth": 0.36, "plastic": 0.32, "rubber": 0.32, "prop_default": 0.34,
    }
    delit_str = delit_map.get(cat, 0.36) if delit_override is None else delit_override

    # 1. Calibrated Multi-Scale Delighting
    mean_lum = float(np.clip(np.median(lum), 0.04, 0.62))
    ratio_macro = np.clip(mean_lum / illum_macro, 0.68, 1.55)
    crevice_lift = np.clip(illum_macro / illum_mid, 0.88, 1.28)
    gain = (ratio_macro ** (delit_str * 0.82)) * (crevice_lift ** (delit_str * 0.28))
    delit_lin = lin * gain[..., None]

    # Calibrate linear albedo floor/ceiling (keeps metals bright enough to reflect, avoids crushed black)
    is_metallic_cat = cat in ("vehicle_metal", "weapon", "bare_metal", "combine_metal", "painted_metal", "rusty_metal")
    min_lin = 0.038 if is_metallic_cat else 0.022
    max_lin = 0.90 if is_metallic_cat else 0.78
    delit_lum = np.maximum(delit_lin[..., 0] * 0.2126 + delit_lin[..., 1] * 0.7152 + delit_lin[..., 2] * 0.0722, 1e-5)
    scale_cal = np.where(
        delit_lum < min_lin, (min_lin + 0.35 * (delit_lum - min_lin)) / delit_lum,
        np.where(delit_lum > max_lin, max_lin / delit_lum, 1.0)
    )
    delit_lin = np.clip(delit_lin * np.clip(scale_cal, 0.45, 2.1)[..., None], 0.0, 1.0)
    delit_rgb = np.clip(np.rint(lin_to_srgb(delit_lin)), 0, 255).astype(np.uint8)
    delit_rgba = np.concatenate([delit_rgb, alpha], axis=-1)

    # 2. Per-Category AO, Roughness, Metalness & Normal Strength
    metal = np.zeros_like(lum)
    norm_str = 2.6
    norm_weights = (0.48, 0.35, 0.17)

    if cat == "skin":
        # Skin vs hair/eyebrow separation
        is_skin_tone = np.clip((warmth - 0.05) * 4.0, 0.0, 1.0) * np.clip((percep - 0.14) * 4.0, 0.0, 1.0)
        cavity = np.clip(1.0 - np.clip(1.0 - local_ratio, 0.0, 1.0) * 0.32, 0.72, 1.0)
        skin_rough = np.clip(0.54 - np.clip((percep - 0.35) * 0.45, -0.06, 0.14) + local_tex * 0.12, 0.38, 0.62)
        hair_rough = np.clip(0.76 + local_tex * 0.12, 0.68, 0.88)
        rough = hair_rough * (1.0 - is_skin_tone) + skin_rough * is_skin_tone
        norm_str = 1.25
        norm_weights = (0.68, 0.24, 0.08)

    elif cat == "hair":
        cavity = np.clip(1.0 - np.clip(1.0 - local_ratio, 0.0, 1.0) * 0.42, 0.58, 1.0)
        rough = np.clip(0.68 + local_tex * 0.16 - np.clip((local_ratio - 1.0) * 0.18, 0.0, 0.14), 0.52, 0.88)
        norm_str = 1.85
        norm_weights = (0.65, 0.25, 0.10)

    elif cat == "character_clothes":
        # 3-material segmentation on HL2 citizen/rebel/Alyx/Barney clothing sheets:
        #   - Hardware (buckles/zippers/buttons): neutral bright high-contrast -> metallic
        #   - Leather (boots/belts/gloves/holsters/straps): very dark non-blue smooth areas -> satin dielectric
        #     (blue denim coveralls/uniforms stay strictly matte cloth — ZERO plastic/vinyl sheen!)
        #   - Cloth/denim/uniform fabric: matte rough dielectric (R = 0.84..0.96)
        cavity = np.clip(1.0 - np.clip(1.0 - local_ratio, 0.0, 1.0) * 0.50, 0.48, 1.0)
        blue_excess = np.clip((lin[..., 2] - lin[..., 0]) / np.maximum(max_c, 0.015), 0.0, 1.0)
        not_denim = np.clip(1.0 - blue_excess * 3.5, 0.0, 1.0)
        is_hardware = np.clip((1.0 - sat * 2.4) * np.clip((local_ratio - 1.12) * 3.2, 0.0, 1.0) * np.clip((percep - 0.36) * 3.0, 0.0, 1.0), 0.0, 1.0)
        is_leather = np.clip((0.20 - percep) * 6.0, 0.0, 1.0) * np.clip((0.24 - local_tex) * 4.5, 0.0, 1.0) * not_denim * (1.0 - is_hardware)
        metal = is_hardware * 0.80
        cloth_rough = np.clip(0.89 + local_tex * 0.06 + (1.0 - cavity) * 0.06, 0.83, 0.97)
        leather_rough = np.clip(0.46 + local_tex * 0.12 + (1.0 - cavity) * 0.12, 0.40, 0.62)
        hw_rough = np.clip(0.28 + (1.0 - cavity) * 0.10, 0.22, 0.42)
        rough = cloth_rough * (1.0 - is_leather) + leather_rough * is_leather
        rough = rough * (1.0 - is_hardware) + hw_rough * is_hardware
        norm_str = 2.45
        norm_weights = (0.48, 0.36, 0.16)

    elif cat == "combine_unit":
        # 3-material tactical segmentation (Metrocops, Soldiers, Elites):
        #   - Armor plates / gas-mask / respirator / shoulder pads: neutral bright smooth -> metallic-satin armor
        #   - Tactical leather boots/gloves/belts: very dark non-blue smooth -> satin leather
        #   - Combat uniform fabric/kevlar: matte rough cloth (no plastic blue tunic!)
        cavity = np.clip(1.0 - np.clip(1.0 - local_ratio, 0.0, 1.0) * 0.52, 0.46, 1.0)
        blue_excess = np.clip((lin[..., 2] - lin[..., 0]) / np.maximum(max_c, 0.015), 0.0, 1.0)
        not_blue_cloth = np.clip(1.0 - blue_excess * 3.0, 0.0, 1.0)
        is_armor_metal = np.clip((1.0 - sat * 2.0) * np.clip((percep - 0.34) * 3.2, 0.0, 1.0) * np.clip((0.40 - local_tex) * 2.5, 0.0, 1.0), 0.0, 1.0)
        is_tact_leather = np.clip((0.18 - percep) * 6.5, 0.0, 1.0) * np.clip((0.26 - local_tex) * 4.0, 0.0, 1.0) * not_blue_cloth * (1.0 - is_armor_metal)
        metal = np.clip(is_armor_metal * 0.65 + np.clip((local_ratio - 1.15) * 2.5, 0.0, 1.0) * (1.0 - sat * 2.0) * 0.30, 0.0, 0.88)
        cloth_r = np.clip(0.86 + local_tex * 0.08 + (1.0 - cavity) * 0.08, 0.80, 0.96)
        leather_r = np.clip(0.42 + local_tex * 0.12 + (1.0 - cavity) * 0.12, 0.36, 0.58)
        armor_r = np.clip(0.28 + local_tex * 0.14 + (1.0 - cavity) * 0.12, 0.22, 0.46)
        rough = cloth_r * (1.0 - is_tact_leather) + leather_r * is_tact_leather
        rough = rough * (1.0 - is_armor_metal) + armor_r * is_armor_metal
        norm_str = 2.75
        norm_weights = (0.42, 0.38, 0.20)

    elif cat == "vehicle_metal":
        # 4-material armored/automotive sheet (APC, Buggy, Jalopy, Airboat, Dog):
        #   - Rubber tires/dark soot (very dark low-sat): metal=0, rough=0.84
        #   - Rust/mud/grime: metal=0, rough=0.82
        #   - Painted armor / car paint: metal=0.52, rough=0.26..0.38
        #   - Bare steel edges / rivets / chrome: metal=0.90, rough=0.18..0.28
        cavity = np.clip(1.0 - np.clip(1.0 - local_ratio, 0.0, 1.0) * 0.55, 0.42, 1.0)
        is_rubber = np.clip((0.18 - percep) * 8.0, 0.0, 1.0) * (1.0 - sat * 1.4)
        is_bare = np.clip((1.0 - sat * 2.0) * np.clip((percep - 0.44) * 3.0, 0.0, 1.0), 0.0, 1.0) * (1.0 - rust_mask)
        edge_wear = np.clip((local_ratio - 1.06) * 2.8, 0.0, 1.0) * (1.0 - rust_mask) * (1.0 - is_rubber)
        base_m = 0.54 * (1.0 - rust_mask * 0.95) * (1.0 - is_rubber * 0.95) * np.clip(cavity * 1.2 - 0.2, 0.25, 1.0)
        metal = np.clip(base_m + (is_bare * 0.38 + edge_wear * 0.32) * (1.0 - rust_mask) * (1.0 - is_rubber), 0.0, 0.96)
        rough = (0.31 - edge_wear * 0.10 - is_bare * 0.08
                 + rust_mask * 0.50 + is_rubber * 0.52 + (1.0 - cavity) * 0.22 + local_tex * 0.14)
        rough = np.clip(rough, 0.16, 0.94)
        norm_str = 3.25
        norm_weights = (0.40, 0.38, 0.22)

    elif cat == "vehicle_tire" or cat == "rubber":
        cavity = np.clip(1.0 - np.clip(1.0 - local_ratio, 0.0, 1.0) * 0.55, 0.45, 1.0)
        rough = np.clip(0.82 + (1.0 - cavity) * 0.12 + local_tex * 0.08, 0.68, 0.95)
        norm_str = 2.8
        norm_weights = (0.45, 0.38, 0.17)

    elif cat == "weapon":
        # Gunmetal steel vs wooden stocks vs dark polymer/rubber grips
        cavity = np.clip(1.0 - np.clip(1.0 - local_ratio, 0.0, 1.0) * 0.50, 0.45, 1.0)
        is_wood_part = np.clip((warmth - 0.18) * sat * 3.5, 0.0, 1.0)
        is_grip = np.clip((0.17 - percep) * 7.5, 0.0, 1.0) * (1.0 - is_wood_part)
        edge_wear = np.clip((local_ratio - 1.05) * 3.0, 0.0, 1.0)
        metal = np.clip(0.80 * (1.0 - is_wood_part) * (1.0 - is_grip * 0.85) + edge_wear * 0.15 * (1.0 - is_wood_part), 0.0, 0.96)
        rough = np.clip(0.28 - edge_wear * 0.08 + is_wood_part * 0.30 + is_grip * 0.42 + (1.0 - cavity) * 0.18 + local_tex * 0.10, 0.18, 0.88)
        norm_str = 2.9
        norm_weights = (0.46, 0.36, 0.18)

    elif cat in ("bare_metal", "combine_metal", "painted_metal", "rusty_metal"):
        base_m_val = {"bare_metal": 0.90, "combine_metal": 0.64, "painted_metal": 0.44, "rusty_metal": 0.48}[cat]
        base_r_val = {"bare_metal": 0.24, "combine_metal": 0.32, "painted_metal": 0.35, "rusty_metal": 0.54}[cat]
        cavity = np.clip(1.0 - np.clip(1.0 - local_ratio, 0.0, 1.0) * 0.56, 0.40, 1.0)
        edge_wear = np.clip((local_ratio - 1.05) * 2.5, 0.0, 1.0) * (1.0 - rust_mask)
        metal = np.clip(
            (base_m_val + edge_wear * 0.28) * (1.0 - rust_mask * 0.95) * np.clip(cavity * 1.25 - 0.25, 0.18, 1.0),
            0.0, 0.96
        )
        rough = np.clip(
            base_r_val - edge_wear * 0.11 + rust_mask * 0.42 + (1.0 - cavity) * 0.26 + local_tex * 0.14,
            0.16, 0.95
        )
        norm_str = 3.2
        norm_weights = (0.42, 0.38, 0.20)

    elif cat == "glass":
        cavity = np.clip(1.0 - np.clip(1.0 - local_ratio, 0.0, 1.0) * 0.22, 0.72, 1.0)
        rough = np.clip(0.08 + local_tex * 0.16 + (1.0 - cavity) * 0.25, 0.06, 0.45)
        norm_str = 1.1

    elif cat in ("marble", "tile", "roof_tile", "floor_tile"):
        cavity = np.clip(1.0 - np.clip(1.0 - local_ratio, 0.0, 1.0) * 0.68, 0.36, 1.0)
        if cat == "roof_tile":
            # Broad, dry, non-metallic lobes on the exposed faces. The
            # recessed overlaps collect dirt. Rain is a separate shader layer.
            relief = np.clip((local_ratio - 1.0) * 0.18, -0.05, 0.06)
            rough = np.clip(0.72 - relief + (1.0 - cavity) * 0.22 + local_tex * 0.10, 0.66, 0.94)
        elif cat == "floor_tile":
            # Boot wear scatters the low sun over the dry quarry tiles.
            # Leave the brightest edge a little smoother. Recessed joints
            # scatter more strongly even at the smallest visible scale.
            grout = np.clip((0.78 - cavity) * 3.8, 0.0, 1.0)
            edge = np.clip((local_ratio - 1.0) * 0.16, -0.08, 0.05)
            rough = np.clip(0.50 - edge + local_tex * 0.12 + grout * 0.36, 0.45, 0.95)
        else:
            # Glazed tile face vs matte recessed grout lines
            grout = np.clip((0.78 - cavity) * 3.8, 0.0, 1.0)
            base_r = 0.20 if cat == "marble" else 0.24
            rough = np.clip(base_r + grout * 0.64 + local_tex * 0.12, 0.14, 0.95)
        norm_str = 1.7 if cat == "marble" else 2.6
        norm_weights = (0.42, 0.40, 0.18)

    elif cat in ("wood", "wood_finished"):
        # Wood plank grain + recessed gaps + metallic bands/brackets on crates (neutral dark/bright trim)
        cavity = np.clip(1.0 - np.clip(1.0 - local_ratio, 0.0, 1.0) * 0.62, 0.40, 1.0)
        is_metal_band = np.clip((0.12 - sat) * 9.0, 0.0, 1.0) * np.clip((percep - 0.18) * 3.0, 0.0, 1.0) if "crate" in mat_name.lower() else 0.0
        base_r = 0.42 if cat == "wood_finished" else 0.64
        metal = np.clip(is_metal_band * 0.72, 0.0, 0.85) if isinstance(is_metal_band, np.ndarray) else np.zeros_like(lum)
        rough = np.clip(base_r - np.clip((local_ratio - 1.0) * 0.22, -0.08, 0.12) + (1.0 - cavity) * 0.28 + local_tex * 0.12 - metal * 0.30, 0.26, 0.95)
        norm_str = 3.3
        norm_weights = (0.44, 0.38, 0.18)

    elif cat == "masonry_rough":
        # Brick / cobblestone / rough stone: strong crevice AO + tactile mortar/stone roughness split
        cavity = np.clip(1.0 - np.clip(1.0 - local_ratio, 0.0, 1.0) * 0.74, 0.34, 1.0)
        rough = np.clip(0.76 - np.clip((local_ratio - 1.02) * 0.35, -0.08, 0.14) + (1.0 - cavity) * 0.24 + local_tex * 0.10, 0.56, 0.97)
        norm_str = 3.6
        norm_weights = (0.38, 0.40, 0.22)

    elif cat == "facade":
        # Facades (building_template / Budapest): matte stucco/brick walls + smoother dark window panes / stone sills
        cavity = np.clip(1.0 - np.clip(1.0 - local_ratio, 0.0, 1.0) * 0.60, 0.42, 1.0)
        is_pane = np.clip((0.26 - percep) * 5.0, 0.0, 1.0) * np.clip((0.22 - local_tex) * 4.5, 0.0, 1.0)
        rough = np.clip(0.82 + (1.0 - cavity) * 0.16 + local_tex * 0.08 - is_pane * 0.62, 0.14, 0.96)
        norm_str = 3.0
        norm_weights = (0.40, 0.40, 0.20)

    elif cat == "asphalt":
        cavity = np.clip(1.0 - np.clip(1.0 - local_ratio, 0.0, 1.0) * 0.58, 0.42, 1.0)
        rough = np.clip(0.74 - np.clip((local_ratio - 1.0) * 0.25, -0.06, 0.12) + (1.0 - cavity) * 0.22 + local_tex * 0.12, 0.54, 0.96)
        norm_str = 3.1
        norm_weights = (0.50, 0.34, 0.16)

    elif cat == "plastic":
        cavity = np.clip(1.0 - np.clip(1.0 - local_ratio, 0.0, 1.0) * 0.42, 0.52, 1.0)
        is_screen = np.clip((0.20 - percep) * 6.0, 0.0, 1.0) * np.clip((0.20 - local_tex) * 5.0, 0.0, 1.0)
        rough = np.clip(0.42 + (1.0 - cavity) * 0.22 + local_tex * 0.14 - is_screen * 0.28, 0.14, 0.88)
        norm_str = 2.2

    elif cat == "cloth":
        cavity = np.clip(1.0 - np.clip(1.0 - local_ratio, 0.0, 1.0) * 0.48, 0.48, 1.0)
        rough = np.clip(0.90 + (1.0 - cavity) * 0.08 + local_tex * 0.06, 0.82, 0.97)
        norm_str = 2.4

    elif cat == "ground":
        cavity = np.clip(1.0 - np.clip(1.0 - local_ratio, 0.0, 1.0) * 0.58, 0.42, 1.0)
        rough = np.clip(0.86 + (1.0 - cavity) * 0.12 + local_tex * 0.08, 0.72, 0.97)
        norm_str = 3.0

    else:  # concrete / prop_default
        cavity = np.clip(1.0 - np.clip(1.0 - local_ratio, 0.0, 1.0) * 0.58, 0.40, 1.0)
        base_r = 0.72 if cat == "prop_default" else 0.82
        rough = np.clip(base_r - np.clip((local_ratio - 1.0) * 0.22, -0.06, 0.10) + (1.0 - cavity) * 0.20 + local_tex * 0.10, 0.48, 0.96)
        norm_str = 2.9

    mrao = np.stack([
        np.clip(np.rint(cavity * 255.0), 0, 255).astype(np.uint8),
        np.clip(np.rint(rough * 255.0), 0, 255).astype(np.uint8),
        np.clip(np.rint(metal * 255.0), 0, 255).astype(np.uint8),
        np.full((h, w), 255, np.uint8),
    ], axis=-1)

    # 3. Multi-scale DirectX Normal Map derived from perceptual height (chroma-damped to avoid painted-logo cliffs)
    normal = build_multiscale_normal(percep, wrap=wrap, strength=norm_str,
                                     fine_w=norm_weights[0], mid_w=norm_weights[1], broad_w=norm_weights[2])
    return delit_rgba, mrao, normal


def find_source_vtf_bytes(rel_tex, src_resolver):
    rel_clean = rel_tex.replace("\\", "/").strip("/")
    if rel_clean.lower().endswith(".vtf"):
        rel_clean = rel_clean[:-4]
    for rel_cand in (f"materials/hd/{rel_clean}.vtf", f"materials/{rel_clean}.vtf"):
        raw = src_resolver.read_bytes(rel_cand)
        if raw:
            return raw, rel_clean
    return None, rel_clean


def texture_name(raw):
    """Normalize a material-relative VTF reference before any input or output access."""
    path = raw.strip().replace("\\", "/").lower()
    if ":" in path or path.startswith("//") or any(ord(c) < 32 or c in '*?"<>|' for c in path):
        return None
    path = path.lstrip("/")
    if path.startswith("materials/"):
        path = path[len("materials/"):]
    if path.endswith(".vtf"):
        path = path[:-4]
    parts = [p for p in path.split("/") if p]
    if not parts or any(p in (".", "..") or p.endswith((" ", ".")) for p in parts):
        return None
    return "/".join(parts)


def _vmt_parameters(raw, resolver=None, chain=()):
    """Read root scalar keys. A texture name mentioned inside a proxy is not a layer."""
    text = raw.removeprefix(b"\xef\xbb\xbf").decode("latin-1")
    tokens = iter(t[1:-1] if t.startswith('"') else t
                  for t in re.findall(r'//[^\r\n]*|"[^"]*"|[{}]|[^\s{}"]+', text)
                  if not t.startswith("//"))
    shader = next(tokens, "").lower()
    if next(tokens, "") != "{":
        return "", {}
    values, inserts, replacements = {}, {}, {}
    depth = 1
    group = ""
    while depth:
        key = next(tokens, None)
        if key is None:
            break
        if key == "}":
            depth -= 1
            continue
        if key.startswith("["):
            continue
        value = next(tokens, None)
        if value in (None, "}"):
            break
        key = key.lower()
        if value == "{":
            if depth == 1:
                group = key
            depth += 1
        elif depth == 1:
            values.setdefault(key, value)
        elif depth == 2 and shader == "patch" and group in ("insert", "replace"):
            (inserts if group == "insert" else replacements)[key] = value
    if shader == "patch" and resolver is not None:
        path = texture_name(values.get("include", ""))
        if not path or path in chain or len(chain) >= 12:
            return "", {}
        source = resolver.read_bytes("materials/" + path + ("" if path.endswith(".vmt") else ".vmt"))
        if not source:
            return "", {}
        shader, values = _vmt_parameters(source, resolver, chain + (path,))
        # Match the two patch operators. Inserting defaults must preserve an authored key.
        for key, value in inserts.items():
            values.setdefault(key, value)
        for key, value in replacements.items():
            if key in values:
                values[key] = value
    return shader, values


def _enabled(value):
    try:
        return float(value) != 0
    except (ValueError, TypeError):
        return False


def extract_vmt_layers(vmt_bytes, resolver=None):
    """Return eligible base textures in layer order, plus alpha-test state."""
    shader, kv = _vmt_parameters(vmt_bytes, resolver)
    if shader in ("", "unlitgeneric", "sprite", "water", "refract", "sky", "modulate",
                  "eyes", "eyerefract", "teeth", "cable", "multiblend"):
        return [], False
    if any(_enabled(kv.get(k)) for k in ("$translucent", "$additive", "$decal", "$multiblend")):
        return [], False
    test = _enabled(kv.get("$alphatest"))
    keys = ["$basetexture"]
    if not test and not _enabled(kv.get("$nocull")):
        keys.append("$basetexture2")
    layers = []
    for key in keys:
        bt = texture_name(kv.get(key, ""))
        if not bt or bt in layers or any(k in bt for k in (
                "tools/", "dev/", "skybox/", "effects/", "sprites/", "particle",
                "lights/", "vgui/", "hud/")):
            continue
        layers.append(bt)
    return layers, test


def extract_vmt_basetexture(vmt_bytes):
    """Compatible single-layer reader for callers outside the BSP converter."""
    layers, test = extract_vmt_layers(vmt_bytes)
    return (layers[0], test) if layers else (None, False)


def catalog_gaps(filename):
    """Fill only missing packed maps on two-layer terrain selected by the runtime."""
    with open(filename, encoding="utf-8-sig", newline="") as file:
        rows = csv.DictReader(file, delimiter="\t", quoting=csv.QUOTE_NONE)
        if not {"base", "mrao", "base2", "mrao2"}.issubset(rows.fieldnames or ()):
            raise ValueError(f"{filename} needs a two-layer r_deferred_material_export table")
        for row in rows:
            if not row["base2"]:
                continue
            for suffix in ("", "2"):
                if row["base"+suffix] and not row["mrao"+suffix]:
                    path = texture_name(row["base"+suffix])
                    if path:
                        yield path


def extract_mdl_materials(mdl_bytes):
    """Parse Source MDL header to collect all material names and cdmaterial search dirs."""
    if not mdl_bytes or len(mdl_bytes) < 232 or mdl_bytes[:4] != b"IDST":
        return []
    numtex, tex_off, numcd, cd_off = struct.unpack_from("<iiii", mdl_bytes, 204)
    if numtex <= 0 or numtex > 512 or numcd <= 0 or numcd > 64:
        return []
    cd_dirs = []
    for i in range(numcd):
        off = struct.unpack_from("<i", mdl_bytes, cd_off + i * 4)[0]
        if 0 <= off < len(mdl_bytes):
            end = mdl_bytes.find(b"\0", off)
            if end > off:
                d = mdl_bytes[off:end].decode("latin-1", errors="ignore").replace("\\", "/").strip("/")
                cd_dirs.append(d)
    if not cd_dirs:
        cd_dirs = [""]
    mats = []
    for i in range(numtex):
        base = tex_off + i * 64
        if base + 4 > len(mdl_bytes):
            break
        name_rel = struct.unpack_from("<i", mdl_bytes, base)[0]
        pos = base + name_rel
        if 0 <= pos < len(mdl_bytes):
            end = mdl_bytes.find(b"\0", pos)
            if end > pos:
                mname = mdl_bytes[pos:end].decode("latin-1", errors="ignore").replace("\\", "/").strip("/")
                for cd in cd_dirs:
                    mats.append((f"{cd}/{mname}" if cd else mname).lower())
    return mats


def extract_bsp_basetextures(bsp_path, src_resolver, include_models=True):
    """Extract world brush $basetextures AND (optionally) all static/entity model $basetextures from a BSP."""
    data = open(bsp_path, "rb").read()

    def lump(idx):
        off, ln = struct.unpack_from("<ii", data, 8 + idx * 16)
        return data[off:off + ln]

    strdata, strtab = lump(43), lump(44)
    mats = set()
    for i in range(len(strtab) // 4):
        off = struct.unpack_from("<i", strtab, i * 4)[0]
        n = strdata[off:strdata.index(b"\0", off)].decode("latin-1").lower()
        n = re.sub(r"^maps/[^/]+/", "", n)
        n = re.sub(r"(_wvt_patch|_-?\d+_-?\d+_-?\d+)$", "", n)
        mats.add(n)

    if include_models:
        # Entity lump (0): find all "model" "*.mdl"
        ent_txt = lump(0).decode("latin-1", errors="ignore")
        mdls = set(m.lower().replace("\\", "/") for m in re.findall(r'"model"\s+"([^"]+\.mdl)"', ent_txt, re.I))
        # Also scan game lump (35) for static prop model strings
        glump = lump(35)
        for m in re.findall(rb'models/[A-Za-z0-9_/.-]+\.mdl', glump, re.I):
            mdls.add(m.decode("latin-1", errors="ignore").lower())
        for mdl_rel in sorted(mdls):
            raw_mdl = src_resolver.read_bytes(mdl_rel)
            if raw_mdl:
                for mm in extract_mdl_materials(raw_mdl):
                    mats.add(mm)

    basetexs = []
    seen = set()
    for m in sorted(mats):
        if any(skip in m for skip in ("tools/", "dev/", "skybox/", "water", "decal", "lights/", "effects/", "sprites/")):
            continue
        raw_vmt = src_resolver.read_bytes(f"materials/{m}.vmt")
        if not raw_vmt:
            continue
        layers, _at = extract_vmt_layers(raw_vmt, src_resolver)
        for bt in layers:
            if bt not in seen:
                seen.add(bt)
                basetexs.append(bt)
    return basetexs


def extract_prefix_basetextures(prefixes, src_resolver):
    """Collect all opaque/alphatest $basetexture paths from VMTs under the given material prefixes."""
    basetexs = []
    seen = set()
    for pref in prefixes:
        p = pref.replace("\\", "/").lstrip("/")
        if not p.startswith("materials/"):
            p = "materials/" + p
        for vmt_rel in src_resolver.list_matching(p, ".vmt"):
            raw_vmt = src_resolver.read_bytes(vmt_rel)
            if not raw_vmt:
                continue
            layers, _at = extract_vmt_layers(raw_vmt, src_resolver)
            for bt in layers:
                if bt not in seen:
                    seen.add(bt)
                    basetexs.append(bt)
    return basetexs


def _outputs_exist(rel, out_root, normal):
    suffixes = ("delit", "mrao", "normal") if normal else ("delit", "mrao")
    return all(os.path.isfile(os.path.join(out_root, f"{rel}_{name}.vtf")) for name in suffixes)


def _convert_one(raw_vtf, rel, out_root, args):
    delit_out = os.path.join(out_root, rel + "_delit.vtf")
    mrao_out = os.path.join(out_root, rel + "_mrao.vtf")
    norm_out = os.path.join(out_root, rel + "_normal.vtf")
    if not args.force and _outputs_exist(rel, out_root, args.normal):
        return ("exists", rel, "")

    rgba, fmt, (orig_w, orig_h) = decode_vtf_bytes(raw_vtf, max_size=args.max_size)
    # Skip tiny 1D LUTs or degenerate textures
    if rgba.shape[0] < 16 or rgba.shape[1] < 16:
        return ("skip", rel, f"too small {rgba.shape[1]}x{rgba.shape[0]}")
    with_alpha = fmt in ("DXT5", "DXT3", "RGBA8888", "BGRA8888") and (rgba[..., 3].min() < 250)
    delit_rgba, mrao_rgba, normal_rgba = delight_and_generate_pbr(rgba, rel, delit_override=args.delit)

    if args.force or not os.path.exists(delit_out):
        write_vtf(delit_out, delit_rgba, is_srgb=True, with_alpha=with_alpha)
    if args.force or not os.path.exists(mrao_out):
        write_vtf(mrao_out, mrao_rgba, is_srgb=False, with_alpha=False)
    if args.normal and (args.force or not os.path.exists(norm_out)):
        write_vtf(norm_out, normal_rgba, is_srgb=False, with_alpha=False, is_normal=True)

    if args.preview:
        os.makedirs(args.preview, exist_ok=True)
        sheet = np.concatenate([rgba[..., :3], delit_rgba[..., :3], mrao_rgba[..., :3], normal_rgba[..., :3]], axis=1)
        safe = rel.replace("/", "_")
        Image.fromarray(sheet).save(os.path.join(args.preview, f"{safe}_pbr.png"))

    return ("ok", rel, f"{orig_w}x{orig_h} {fmt}")


def main():
    ap = argparse.ArgumentParser(description="HL2RPM Offline Category-Aware PBR VTF Converter")
    ap.add_argument("textures", nargs="*", help="Relative texture paths (e.g. brick/brickwall003a)")
    ap.add_argument("--bsp", nargs="*", help="Scan one or more .bsp maps and convert their brush & model textures")
    ap.add_argument("--no-models", action="store_true", help="When scanning --bsp, skip entity/static-prop models")
    ap.add_argument("--prefix", nargs="*", help="Convert all VMTs under material prefixes (e.g. models/humans/group01/)")
    ap.add_argument("--catalog", action="append", help="Convert missing terrain layers in an exported materials.tsv (repeatable)")
    ap.add_argument("--list-only", action="store_true", help="Print input texture names without generating any VTF files")
    ap.add_argument("--file", help="Single loose .vtf file path to convert")
    ap.add_argument("--mod", default=DEFAULT_MOD, help="Target mod directory (default: hl2rpm)")
    ap.add_argument("--ref", default=DEFAULT_REF, help="Optional unpacked HL2/EP2 directory")
    ap.add_argument("--steam", default=DEFAULT_STEAM_COMMON, help="Steam common dir for HL2/SDK 2013 VPKs")
    ap.add_argument("--out-dir", help="Override output root directory (default: <mod>/materials/pbr)")
    ap.add_argument("--delit", type=float, default=None, help="Override delighting strength (0.0..1.0)")
    ap.add_argument("--normal", action="store_true", help="Also generate multi-scale DirectX _normal.vtf")
    ap.add_argument("--max-size", type=int, default=1024, help="Max texture dimension (default: 1024 for 2GB VRAM)")
    ap.add_argument("--jobs", type=int, default=6, help="Parallel worker threads")
    ap.add_argument("--preview", help="Optional directory to save side-by-side PNG previews")
    ap.add_argument("--limit", type=int, default=0, help="Max textures to convert")
    ap.add_argument("--force", action="store_true", help="Overwrite existing output VTFs")
    args = ap.parse_args()

    out_root = args.out_dir or os.path.join(args.mod, "materials", "pbr")
    resolver = AssetSource(args.mod, args.ref, args.steam)
    wanted = []
    seen = set()

    def _add_bt(bt):
        bt = texture_name(bt)
        if not bt:
            ap.error("Expected a material-relative texture name")
        if bt not in seen:
            seen.add(bt)
            wanted.append(bt)

    for table in args.catalog or ():
        try:
            for texture in catalog_gaps(table):
                _add_bt(texture)
        except (OSError, ValueError) as problem:
            ap.error(str(problem))
    if args.bsp:
        for bsp in args.bsp:
            if os.path.isfile(bsp):
                for bt in extract_bsp_basetextures(bsp, resolver, include_models=not args.no_models):
                    _add_bt(bt)
            else:
                print(f"[WARN] BSP not found: {bsp}")
    if args.prefix:
        for bt in extract_prefix_basetextures(args.prefix, resolver):
            _add_bt(bt)
    for t in args.textures:
        _add_bt(t.replace("\\", "/").strip("/").lower())

    if args.limit > 0:
        wanted = wanted[:args.limit]

    # Keep at most two source images per worker in flight. A whole episode
    # may reference thousands of VTFs, especially with a second layer.
    if args.file:
        name = texture_name(os.path.basename(args.file))
        if not name:
            ap.error("Missing texture name")
        if name in wanted:
            wanted.remove(name)
        wanted.insert(0, name)
    if not wanted:
        if args.catalog:
            print("No missing terrain layers.")
            return 0
        print("No input textures found.")
        return 1
    if args.list_only:
        for name in wanted:
            print(name)
        return 0

    print(f"Converting {len(wanted)} textures (normal={args.normal}, force={args.force}, jobs={args.jobs})...")
    ok_cnt = exists_cnt = skip_cnt = err_cnt = miss_cnt = 0
    with ThreadPoolExecutor(max_workers=max(1, args.jobs)) as ex:
        requests = iter(enumerate(wanted))
        pending = {}
        while True:
            while len(pending) < 2 * max(1, args.jobs):
                item = next(requests, None)
                if item is None:
                    break
                index, rel = item
                if not args.force and _outputs_exist(rel, out_root, args.normal):
                    exists_cnt += 1
                    continue
                if index == 0 and args.file:
                    with open(args.file, "rb") as source:
                        raw = source.read()
                else:
                    raw, rel = find_source_vtf_bytes(rel, resolver)
                if not raw:
                    print(f"[MISS] {rel}")
                    miss_cnt += 1
                    continue
                pending[ex.submit(_convert_one, raw, rel, out_root, args)] = rel
            if not pending:
                break
            for fut in wait(pending, return_when=FIRST_COMPLETED).done:
                rel = pending.pop(fut)
                try:
                    status, _, info = fut.result()
                    if status == "ok":
                        ok_cnt += 1
                        if ok_cnt <= 25 or ok_cnt % 25 == 0:
                            print(f"[OK {ok_cnt}] {rel} ({info})")
                    elif status == "exists":
                        exists_cnt += 1
                    else:
                        skip_cnt += 1
                except Exception as exc:
                    err_cnt += 1
                    print(f"[ERR] {rel}: {exc}")

    print(f"Done: {ok_cnt} converted, {exists_cnt} existing, {skip_cnt} skipped, "
          f"{miss_cnt} missing, {err_cnt} errors -> {out_root}")
    return int(bool(err_cnt or (miss_cnt and not ok_cnt + exists_cnt)))


if __name__ == "__main__":
    sys.exit(main())
