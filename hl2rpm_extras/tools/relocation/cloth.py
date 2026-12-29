"""Shared StudioMDL writer for local props and inventory models."""
from __future__ import annotations

from pathlib import Path
import struct
import subprocess

from signshop import write_vtf


MODEL_FILES = (".mdl", ".vvd", ".dx90.vtx")


def files(model, material):
    return [model+s for s in MODEL_FILES] + [material+s for s in (".vtf", ".vmt")]


def cut(work, model, material, geometry, *, surface="cloth", mass=None, hull=None, compound=False):
    name = Path(model).name
    work.mkdir(parents=True, exist_ok=True)
    rest = 'version 1\nnodes\n0 "root" -1\nend\nskeleton\ntime 0\n0 0 0 0 0 0 0\nend\n'

    def write_mesh(filename, data):
        p, n, uv, tris = data
        with (work / filename).open("w", encoding="ascii", newline="\n") as out:
            out.write(rest+"triangles\n")
            for tri in tris:
                out.write(Path(material).name+"\n")
                # StudioMDL flips triangle order when importing an SMD.
                # These meshes have outward normals and a positive cross product.
                # A second flip would show the underside in a one-sided pass.
                for i in tri:
                    out.write("0 %.5f %.5f %.5f %.5f %.5f %.5f %.5f %.5f\n" %
                              (*p[i], *n[i], uv[i, 0], 1-uv[i, 1]))
            out.write("end\n")

    write_mesh(f"{name}.smd", geometry)
    (work / "still.smd").write_text(rest, encoding="ascii")
    qc = work / f"{name}.qc"
    collision = ""
    if mass is not None or hull is not None or compound:
        if mass is None or mass <= 0 or hull is None:
            raise ValueError("A physics model needs a mass and a collision mesh")
        write_mesh(f"{name}_hull.smd", hull)
        option = "\n    $concave" if compound else ""
        collision = f'''$collisionmodel "{name}_hull.smd"
{{
    $mass {mass:g}{option}
    $inertia 2.5
    $damping 0.12
    $rotdamping 3
}}
'''
    qc.write_text(f'''$modelname "city27/{name}.mdl"
$staticprop
$origin 0 0 0 -90
$body "{surface}" "{name}.smd"
$surfaceprop "{surface}"
$cdmaterials "models/city27"
$sequence "idle" "still.smd" fps 1
{collision}''', encoding="ascii")
    return qc


def build(work, game, bindir, env, model, material, geometry, pattern, *,
          surface="cloth", mass=None, hull=None, compound=False):
    qc = cut(work, model, material, geometry, surface=surface, mass=mass, hull=hull, compound=compound)
    fabric = game / material
    fabric.parent.mkdir(parents=True, exist_ok=True)
    write_vtf(str(fabric.with_suffix(".vtf")), pattern, 0x10, False)
    fabric.with_suffix(".vmt").write_text(f'''"VertexLitGeneric"
{{
    "$basetexture" "models/city27/{fabric.name}"
    "$surfaceprop" "{surface}"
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
    if mass is not None:
        with (game / (model+".phy")).open("rb") as src:
            size, _, solids, checksum = struct.unpack("<4I", src.read(16))
        if size != 16 or solids != 1:
            raise RuntimeError(f"Expected one physics hull for {model}")
        sums.append(checksum)
    if len(set(sums)) != 1:
        raise RuntimeError(f"StudioMDL mismatch {sums} in {work}")
