"""Measure contact in the compiled seated sequences with the actual packet and citizen meshes.

Run with the Blender Python environment used by the City 27 art tools.
Checks the three local animations of each blend, after StudioMDL compression.
This doesn't sample look-at controllers or the blend from a different activity.
"""
import argparse
from collections import Counter
from pathlib import Path
import struct

import bpy  # registers Blender's mathutils
from mathutils.bvhtree import BVHTree
import numpy as np

from rpm_anim import body, build, qmath, rig
from rpm_anim.sets import parcel, sit_chair
from dlgedit.world import anim
from dlgedit.world.mdl import read_sequences


def decode(game, skel):
    name = f"models/city27/rpm_{skel}_parcel.mdl"
    data = (game / name).read_bytes()
    src = anim.Source(rig.game_fs(), name, data, None)
    actor = rig.Rig.from_model(build.SKELETONS[skel]["rig"])
    index = [actor.index(key) for key in src.bones.names]
    if len(set(index)) != len(actor):
        raise ValueError(f"Incomplete skeleton for {skel}")
    expected = [parcel.PREFIX + part for part in parcel.PARTS]
    if [key for key, _ in read_sequences(data)] != expected:
        raise ValueError(f"Unexpected sequence order in {name}")
    seq_offset = struct.unpack_from("<i", data, 192)[0]
    result = {}
    for i, key in enumerate(expected):
        base = seq_offset + i * 212
        n, offset = struct.unpack_from("<ii", data, base + 56)
        if n != len(sit_chair.SEAT_HEIGHTS):
            raise ValueError(f"Missing height in {key}")
        clips = []
        for aid in struct.unpack_from(f"<{n}h", data, base + offset):
            fps, _, frames = src.anim_info(aid)
            c = actor.rest_clip(frames, fps, key)
            for f in range(frames):
                p, q = src.sample(aid, f)
                c.pos[f, index] = p
                c.quat[f, index] = q
            clips.append(c)
        result[key] = clips
    return actor, result


def at_height(tracks, height):
    heights = sit_chair.SEAT_HEIGHTS
    if not heights[0] <= height <= heights[-1]:
        raise ValueError(height)
    i = min(len(heights)-2, max(0, int(np.searchsorted(heights, height)) - 1))
    blend = (height - heights[i]) / (heights[i+1] - heights[i])
    a, b = tracks[i:i+2]
    return rig.Clip(a.rig, a.pos * (1-blend) + b.pos * blend, qmath.slerp(a.quat, b.quat, blend),
                    a.fps, a.name)


def regions(mesh):
    # Contact with the arms and the gripping fingers is expected. Use the
    # dominant bone on each vertex, and only triangles outside those groups.
    group = []
    for name in mesh.rig.names:
        stem = name.rsplit("_", 1)[-1].lower()
        if any(k in stem for k in ("finger", "hand", "arm", "clavicle", "ulna", "bicep", "wrist", "elbow")):
            group.append("grip")
        elif stem in ("pelvis", "calf", "foot", "toe0", "thigh"):
            group.append("legs")
        elif "neck" in stem or "head" in stem:
            group.append("head")
        else:
            group.append("body")
    major = mesh.B[np.arange(len(mesh.B)), mesh.W.argmax(1)]
    tags = np.array(group)[mesh.map[major]][mesh.I]
    keep = np.all(tags != "grip", axis=1)
    return mesh.I[keep].tolist(), tags[keep, 0]


def check(actor, poses, citizen, heights, step):
    # The worker variant has extra elbow bones. As with $includemodel,
    # resolve the shared channels by name onto the particular civilian rig.
    if actor.source != citizen:
        actor = rig.Rig.from_model(citizen)
        poses = {key: [rig.remap(c, actor) for c in clips] for key, clips in poses.items()}
    person = body.Body(citizen, actor)
    packet = body.Body("models/weapons/w_package.mdl", actor)
    faces, labels = regions(person)
    bag = packet.I.tolist()
    r, l = actor.index("r_hand"), actor.index("l_hand")
    bad = []
    for height in heights:
        total = 0
        worst = 0.0
        for name, tracks in poses.items():
            clip = at_height(tracks, height)
            p, q = clip.world()
            rel = qmath.rotate(qmath.conj(q[:, r]), p[:, l] - p[:, r])
            deviation = np.linalg.norm(rel - rel[0], axis=1)
            if not np.isfinite(deviation).all() or deviation.max() > 0.30:
                bad.append((name, height, "lost grip", deviation.max()))
            worst = max(worst, deviation.max())
            for i in sorted({*range(0, clip.frames, step), clip.frames-1}):
                human_tree = BVHTree.FromPolygons(person.skin(p[i], q[i]).tolist(), faces, all_triangles=True)
                pack_tree = BVHTree.FromPolygons(packet.skin(p[i], q[i]).tolist(), bag, all_triangles=True)
                hits = Counter(labels[j] for j, _ in human_tree.overlap(pack_tree))
                if hits:
                    bad.append((name, height, i, dict(hits)))
                total += 1
        print(f"{citizen} seat {height:g} / {total} frames / max wrist drift {worst:.3f} HU", flush=True)
    if bad:
        raise ValueError(f"{citizen} has {len(bad)} contact or grip failures. First five {bad[:5]}")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    for key in ("game", "mod", "sdk"):
        parser.add_argument("--" + key, type=Path, required=True)
    parser.add_argument("--heights", nargs="+", type=float, default=[16.0])
    parser.add_argument("--step", type=int, default=1)
    args = parser.parse_args()
    if args.step < 1:
        parser.error("Frame step must be positive")
    rig.dec.MOD = str(args.mod.resolve())
    rig.dec.SDK = str(args.sdk.resolve())
    for skel, models in [("female", ["group01/female_01", "group01/female_07"]),
                         ("male", ["group02/male_04"])]:
        actor, poses = decode(args.game, skel)
        for model in models:
            check(actor, poses, f"models/humans/{model}.mdl", args.heights, args.step)


if __name__ == "__main__":
    main()
