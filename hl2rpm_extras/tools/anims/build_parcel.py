"""Build only City 27's parcel motion libraries in an empty preview.

Call from stage_campaign. Model inputs are resolved through the installed
mod. No writable path points to the installed model or animation library.
"""
from pathlib import Path
import argparse
import os
import struct
import subprocess
import sys

import numpy as np

from rpm_anim import build, qmath, rig
from rpm_anim.sets import parcel, sit_chair
from dlgedit.world.mdl import read_includes, read_sequences
import parcel_release

TOOLS = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(TOOLS / "perf"))
import meridian


def compile_qc(sdk, game, qc):
    qc = Path(qc)
    cmd = [str(sdk / "bin/x64/studiomdl.exe"), "-nop4", "-game", str(game), str(qc)]
    proc = subprocess.run(cmd, env=dict(os.environ, VPROJECT=str(game)), cwd=qc.parent,
                          stdout=subprocess.PIPE, stderr=subprocess.STDOUT)
    qc.with_suffix(".log").write_bytes(proc.stdout)
    if proc.returncode or b"WARNING" in proc.stdout or b"ERROR" in proc.stdout:
        raise RuntimeError(proc.stdout.decode(errors="replace")[-1600:])


def check_grip(clip):
    """Catch a grip going out of reach without depending on the rendered mesh."""
    points, angles = clip.world()
    r, l = (clip.rig.index(k + "_hand") for k in ("r", "l"))
    delta = qmath.rotate(qmath.conj(angles[:, r]), points[:, l] - points[:, r])
    slip = np.max(np.linalg.norm(delta - delta[0], axis=1))
    if not np.isfinite(slip) or slip > 0.01:
        raise ValueError(f"{clip.name} loses its grip by {slip:.2f} units")
    if clip.loop and not np.allclose(points[-1], points[0], atol=1e-4):
        raise ValueError(f"{clip.name} does not loop cleanly")


def build_one(sdk, game, work, skel):
    info = build.SKELETONS[skel]
    addon = f"city27/rpm_{skel}_parcel.mdl"
    shared = info["shared"]
    fs = rig.game_fs()
    old = fs.read(shared)
    includes = [f"models/hl2rpm/anims/mb_{skel}_shared.mdl", f"models/hl2rpm/anims/rpm_{skel}_anims.mdl"]
    chain = [*includes, "models/" + addon]
    if not old or read_includes(old) not in (includes, chain) or not all(fs.read(p) for p in includes):
        raise ValueError(f"Expected the HL2RPM shared citizen library in {shared}")
    actor = rig.Rig.from_model(info["rig"])
    sit_chair.configure(actor, skel)
    seqs = []
    heights = sit_chair.SEAT_HEIGHTS
    for part in parcel.PARTS:
        clips = [parcel.pose(actor, skel, h, part) for h in heights]
        for c in clips:
            check_grip(c)
        seqs.append(build.Seq(parcel.PREFIX + part, clips, blend=("rpm_seat_h", heights[0], heights[-1])))
    src = work / skel
    qc, params = build.write_library(skel, seqs, actor, destination=(src, addon))
    compile_qc(sdk, game, qc)
    compile_qc(sdk, game, build.write_hook_qc(skel, src, params, [addon]))
    data = (game / shared).read_bytes()
    if read_includes(data) != chain or read_sequences(data) != read_sequences(old):
        raise ValueError(f"Unexpected shared wrapper {shared}")
    library = game / "models" / addon
    if [s[0] for s in read_sequences(library.read_bytes())] != [s.name for s in seqs]:
        raise ValueError(f"Missing parcel poses in {library}")
    for mdl in (game / shared, library):
        checks = {struct.unpack_from("<I", mdl.with_suffix(ext).read_bytes(), offs)[0]
                  for ext, offs in ((".mdl", 8), (".vvd", 8), (".dx90.vtx", 16))}
        if len(checks) != 1:
            raise ValueError(f"Mixed model files for {mdl}")
    print(skel, library.stat().st_size, "bytes", len(seqs), "sequences", flush=True)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    for name in ("mod", "sdk", "out"):
        parser.add_argument("--" + name, type=Path, required=True)
    args = parser.parse_args()
    mod, sdk, out = args.mod.resolve(), args.sdk.resolve(), args.out.resolve()
    if out.is_relative_to(mod) or out.is_relative_to(sdk):
        raise ValueError("Build outside the source mount and SDK")
    game = out / "hl2rpm"
    out.mkdir(parents=True, exist_ok=False)
    policy = parcel_release.bind_mount(mod, out)
    game.mkdir()
    (game / "gameinfo.txt").write_text(meridian.mount_game(mod), encoding="utf-8")
    rig.dec.MOD = str(mod)
    rig.dec.SDK = str(sdk)
    for skel in ("female", "male"):
        build_one(sdk, game, out, skel)
    if parcel_release.mount_policy(mod) != policy.read_bytes():
        raise RuntimeError("Installed animation files changed during the build")


if __name__ == "__main__":
    main()
