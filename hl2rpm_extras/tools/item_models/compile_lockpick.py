# -*- coding: utf-8 -*-
"""HL2RPM: compile the 3D Fallout-style lockpicking kit (VTF/VMT + studiomdl).

Reads baked PNGs and SMDs from src/hl2rpm_extras/modelsrc/lockpick/ and installs:
  - materials/models/hl2rpm/lockpick/*.vtf, *.vmt
  - models/hl2rpm/lockpick/{lock_body,lock_cylinder,lock_wrench,lock_pin,lock_pin_stub,lock_pin_snap}.mdl
"""
import os
import struct
import subprocess
import sys

import numpy as np
from PIL import Image

HERE = os.path.dirname(os.path.abspath(__file__))
TOOLS = os.path.dirname(HERE)
sys.path.insert(0, TOOLS)
import hd_textures  # noqa: E402

SRC = r"E:\SourceModding\HL2RPMSOURCE\sdk-2025-x64\src\hl2rpm_extras\modelsrc\lockpick"
SDK_BIN = r"E:\Steam\steamapps\common\Source SDK Base 2013 Singleplayer\bin"
MOD = r"E:\Steam\steamapps\sourcemods\hl2rpm"
MAT = "models/hl2rpm/lockpick"

MATERIALS = {
    "lock_body":          dict(metal=0.88, spec=1.0, prop="metal",     phong=18, boost=2.2),
    "lock_cylinder":      dict(metal=0.92, spec=1.0, prop="metal",     phong=22, boost=2.6),
    "lock_wrench_metal":  dict(metal=0.95, spec=1.0, prop="metal",     phong=28, boost=3.0),
    "lock_wrench_handle": dict(metal=0.04, spec=0.9, prop="plastic",   phong=24, boost=1.4),
    "lock_pin":           dict(metal=0.92, spec=1.0, prop="chainlink", phong=24, boost=2.6),
}

RIGID_MODELS = [
    "lock_body",
    "lock_cylinder",
    "lock_wrench",
    "lock_pin_stub",
    "lock_pin_snap",
]


def normal_mips(img):
    levels = [img]
    cur = img.astype(np.float32)
    while cur.shape[0] > 1 or cur.shape[1] > 1:
        h, w = cur.shape[:2]
        nh, nw = max(1, h // 2), max(1, w // 2)
        if h > 1 and w > 1:
            cur = cur.reshape(nh, 2, nw, 2, 4).mean((1, 3))
        elif h > 1:
            cur = cur.reshape(nh, 2, 1, 4).mean(1)
        else:
            cur = cur.reshape(1, nw, 2, 4).mean(2)
        n = cur[..., :3] / 127.5 - 1.0
        n /= np.maximum(np.linalg.norm(n, axis=-1, keepdims=True), 1e-5)
        cur = np.concatenate([(n + 1.0) * 127.5, cur[..., 3:]], -1)
        levels.append(np.clip(np.rint(cur), 0, 255).astype(np.uint8))
    return levels


def write_normal_vtf(path, img):
    """DXT5: xyz normal + gloss in alpha; 0x80=normal, 0x2000=8bit alpha, 0x10=aniso."""
    h, w = img.shape[:2]
    levels = normal_mips(img)
    thumb = np.array(Image.fromarray(levels[0][..., :3]).resize((16, 16), Image.BOX))
    header = struct.pack("<4sII", b"VTF\0", 7, 2)
    header += struct.pack("<I", 80)
    header += struct.pack("<HHIHH", w, h, 0x80 | 0x2000 | 0x10, 1, 0)
    header += b"\0" * 4
    header += struct.pack("<3f", 0.5, 0.5, 1.0)
    header += b"\0" * 4
    header += struct.pack("<f", 1.0)
    header += struct.pack("<iBiBB", 15, len(levels), 13, 16, 16)
    header += struct.pack("<H", 1)
    header += b"\0" * (80 - len(header))
    body = hd_textures.encode_dxt(np.concatenate([thumb, np.full((16, 16, 1), 255, np.uint8)], -1), False)
    for lv in reversed(levels):
        body += hd_textures.encode_dxt(lv, True)
    with open(path, "wb") as f:
        f.write(header + body)


def build_textures():
    out = os.path.join(MOD, "materials", *MAT.split("/"))
    os.makedirs(out, exist_ok=True)
    for name, cfg in MATERIALS.items():
        base = np.array(Image.open(os.path.join(SRC, name + "_base.png")).convert("RGB"))
        rough = np.array(Image.open(os.path.join(SRC, name + "_rough.png")).convert("L"))
        norm = np.array(Image.open(os.path.join(SRC, name + "_normal.png")).convert("RGB"))
        rgba = np.concatenate([base, np.full(base.shape[:2] + (1,), 255, np.uint8)], -1)
        hd_textures.write_vtf(os.path.join(out, name + ".vtf"), rgba, 0x10, False)
        gloss = 255 - rough
        write_normal_vtf(os.path.join(out, name + "_n.vtf"), np.dstack([norm, gloss]))
        vmt = (
            '"VertexLitGeneric"\n'
            '{\n'
            f'\t"$basetexture"\t\t"{MAT}/{name}"\n'
            f'\t"$bumpmap"\t\t\t"{MAT}/{name}_n"\n'
            f'\t"$surfaceprop"\t\t"{cfg["prop"]}"\n\n'
            '\t// Deferred PBR preview shader: gloss in bump alpha\n'
            '\t"$pbr_roughness"\t"0"\n'
            f'\t"$pbr_metalness"\t"{cfg["metal"]:.2f}"\n'
            f'\t"$pbr_specular"\t\t"{cfg["spec"]:.2f}"\n'
            '\t"$pbr_glossmask"\t"1"\n\n'
            '\t// Stock forward renderer fallback (-nodeferred)\n'
            '\t"$phong"\t\t\t"1"\n'
            f'\t"$phongexponent"\t"{cfg["phong"]}"\n'
            f'\t"$phongboost"\t\t"{cfg["boost"]:.1f}"\n'
            '\t"$phongalbedotint"\t"1"\n'
            '\t"$phongfresnelranges"\t"[0.7 0.85 1]"\n'
            '}\n'
        )
        with open(os.path.join(out, name + ".vmt"), "w", encoding="ascii", newline="\n") as f:
            f.write(vmt)
        print(f"  [tex] {name}: {base.shape[1]}x{base.shape[0]} -> VTF + VMT")


def run_studiomdl(qcp, expected_mdl):
    r = subprocess.run(
        [os.path.join(SDK_BIN, "studiomdl.exe"), "-game", MOD, "-nop4", qcp],
        cwd=SRC,
        capture_output=True,
        text=True,
        errors="replace",
    )
    txt = r.stdout + r.stderr
    bad = [l for l in txt.splitlines() if "ERROR" in l.upper() or "WARNING" in l.upper()]
    for l in bad[:10]:
        print("    " + l)
    out_mdl = os.path.join(MOD, "models", *expected_mdl.split("/"))
    if r.returncode != 0 or not os.path.exists(out_mdl):
        print(txt[-2500:])
        raise SystemExit(f"studiomdl failed on {qcp} (exit {r.returncode})")
    print(f"  [mdl] {expected_mdl} ({os.path.getsize(out_mdl)} bytes)")


def build_models():
    for name in RIGID_MODELS:
        qc = (
            f'$modelname "hl2rpm/lockpick/{name}.mdl"\n'
            '$origin 0 0 0 -90\n'
            f'$body "body" "{name}.smd"\n'
            '$surfaceprop "metal"\n'
            f'$cdmaterials "{MAT}"\n'
            '$sequence "idle" "rigid_idle.smd" fps 1\n'
        )
        qcp = os.path.join(SRC, name + ".qc")
        with open(qcp, "w", encoding="ascii", newline="\n") as f:
            f.write(qc)
        run_studiomdl(qcp, f"hl2rpm/lockpick/{name}.mdl")

    # Skinned 5-bone bobby pin with elastic bend sequence!
    qc_pin = (
        '$modelname "hl2rpm/lockpick/lock_pin.mdl"\n'
        '$origin 0 0 0 -90\n'
        '$body "body" "lock_pin.smd"\n'
        '$surfaceprop "chainlink"\n'
        f'$cdmaterials "{MAT}"\n'
        '$sequence "idle" "lock_pin_idle.smd" fps 1\n'
        '$sequence "bend" "lock_pin_bend.smd" fps 20\n'
    )
    qcp = os.path.join(SRC, "lock_pin.qc")
    with open(qcp, "w", encoding="ascii", newline="\n") as f:
        f.write(qc_pin)
    run_studiomdl(qcp, "hl2rpm/lockpick/lock_pin.mdl")


if __name__ == "__main__":
    print("== Building HL2RPM 3D Lockpick textures ==")
    build_textures()
    print("== Compiling HL2RPM 3D Lockpick models ==")
    build_models()
    print("== Done! ==")
