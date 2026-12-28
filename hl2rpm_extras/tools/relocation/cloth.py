"""Compile original fabric props with a shared, verified StudioMDL layout."""
from __future__ import annotations

from pathlib import Path
import struct
import subprocess

from signshop import write_vtf


MODEL_FILES = (".mdl", ".vvd", ".dx90.vtx")


def files(model, material):
    return [model+s for s in MODEL_FILES] + [material+s for s in (".vtf", ".vmt")]


def cut(work, model, material, geometry):
    name = Path(model).name
    work.mkdir(parents=True, exist_ok=True)
    rest = 'version 1\nnodes\n0 "root" -1\nend\nskeleton\ntime 0\n0 0 0 0 0 0 0\nend\n'
    p, n, uv, tris = geometry
    with (work / f"{name}.smd").open("w", encoding="ascii", newline="\n") as out:
        out.write(rest+"triangles\n")
        for tri in tris:
            out.write(Path(material).name+"\n")
            for i in reversed(tri):
                out.write("0 %.5f %.5f %.5f %.5f %.5f %.5f %.5f %.5f\n" %
                          (*p[i], *n[i], uv[i, 0], 1-uv[i, 1]))
        out.write("end\n")
    (work / "still.smd").write_text(rest, encoding="ascii")
    qc = work / f"{name}.qc"
    qc.write_text(f'''$modelname "city27/{name}.mdl"
$staticprop
$origin 0 0 0 -90
$body "cloth" "{name}.smd"
$surfaceprop "cloth"
$cdmaterials "models/city27"
$sequence "idle" "still.smd" fps 1
''', encoding="ascii")
    return qc


def build(work, game, bindir, env, model, material, geometry, pattern):
    qc = cut(work, model, material, geometry)
    fabric = game / material
    fabric.parent.mkdir(parents=True, exist_ok=True)
    write_vtf(str(fabric.with_suffix(".vtf")), pattern, 0x10, False)
    fabric.with_suffix(".vmt").write_text(f'''"VertexLitGeneric"
{{
    "$basetexture" "models/city27/{fabric.name}"
    "$surfaceprop" "cloth"
}}
''', encoding="ascii")
    cmd = [str(bindir / "studiomdl.exe"), "-game", str(game), "-nop4", str(qc.resolve())]
    log = qc.with_suffix(".log")
    with log.open("wb") as out:
        status = subprocess.run(cmd, env=env, cwd=work, stdout=out, stderr=subprocess.STDOUT)
    if status.returncode or not all((game / i).is_file() for i in files(model, material)):
        raise RuntimeError(log.read_text(errors="replace")[-1600:])
    # Check that all three compiled pieces belong to this mesh.
    sums = []
    for suffix, offset in zip(MODEL_FILES, (8, 8, 16)):
        with (game / (model+suffix)).open("rb") as src:
            src.seek(offset)
            sums.append(struct.unpack("<I", src.read(4))[0])
    if len(set(sums)) != 1:
        raise RuntimeError(f"StudioMDL mismatch {sums} in {work}")
