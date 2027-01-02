"""Blender source for the railway register at Window Two.

Each named collection keeps the same axis convention as the model and VMF.
Use the first collection with entry_open for the animation preview.
"""
from __future__ import annotations

import json
from math import sin, cos, pi
from pathlib import Path
import sys

import bpy
from mathutils import Vector

sys.path.insert(0, str(Path(__file__).resolve().parent))
import station_iron as shop
from station_iron import X, Y, Z, Work, clip_rect
from file_press import (NAME, FRAMES, CONTACT, FPS, BONES, CARDS, COLOUR,
                        LIFT, AXLE, RADIUS, bed, uv, pose, skeleton)


def chart(key, u, v, sx, sy):
    return uv(key, u/max(.001, sx), v/max(.001, sy))


def plate(m, x, y, z, width, depth, height, radius, key, *, flat=False):
    # Form curved corners in plan and roll a small return into the
    # enamel edge. The contact patch stays planar at every LOD.
    n = (4, 2, 1)[m.lod] if radius > .45 else 1
    rings = []
    for h in (z, z+height):
        ring = []
        for k, (ix, iy) in enumerate(((1, 1), (-1, 1), (-1, -1), (1, -1))):
            for i in range(n+1):
                a = (k+i/n)*pi/2
                u = x+ix*(width/2-radius)+radius*cos(a)
                v = y+iy*(depth/2-radius)+radius*sin(a)
                ring.append(Vector((u, v, h) if flat else bed(u, v, h)))
        rings.append(ring)
    m.skin(rings, key)


def band(m, p, q, w, h, key, r=0.):
    m.beam(bed(*p), bed(*q), w, h, X, key, r)


def deck(m):
    m.section("casting.foot")
    plate(m, 0, 6.36, .0, 22.93, 26.03, .51, 1.44, "tyre", flat=True)
    plate(m, 0, 6.36, .49, 23.8, 26.78, .38, 1.67, "gloss", flat=True)
    # Inclined plate on a cast wedge. The thick end faces the clerk.
    lower, upper = [], []
    for x, y in clip_rect(22.6, 25.4, 1.55):
        top = Vector(bed(x, y+6.44, -.48))
        lower.append(Vector((top.x, top.y, .84)))
        upper.append(top)
    m.skin([lower, upper], "body")
    m.section("casting.bed")
    plate(m, 0, 6.39, -.60, 23.87, 27.28, .60, 1.47, "gloss")
    plate(m, 0, 5.34, -.04, 18.52, 23.42, .10, .54, "nickel")
    for sign in (-1, 1):
        x = sign*9.49
        band(m, (x, -6.51, .17), (x, 16.65, .17), .68, .48, "brass", .12)
    if m.lod == 0:
        for u in (-10.82, 10.82):
            for v in (-4.9, 18.21):
                m.round(bed(u, v, -.05), bed(u, v, .091), .29, X, "nickel", 8)
                band(m, (u, v-.22, .083), (u, v+.22, .083), .055, .025, "tyre")


def carriage(m):
    m.section("casting.yoke")
    for side in (-1, 1):
        x = 10.5*side
        # A continuous C-shaped casting ties each bearing shoe to the
        # throat. Leave the front open so the passenger sees the strike.
        spine = [(x, 2.91, .05), (x, 2.91, 1.51)]
        steps = (6, 3, 2)[m.lod]
        for j in range(1, steps+1):
            a = pi*.5*j/steps
            spine.append((x, 6.94-4.03*cos(a), 1.51+4.03*sin(a)))
        spine.extend([(x, 11.34, 5.54), (x, 13.11, 4.57), (x, 14.65, .06)])
        m.sweep([bed(*p) for p in spine], clip_rect(2.41, 2.18, 0 if m.lod else .41), X, "body")
        m.round(bed(x-.98, *AXLE[1:]), bed(x+.98, *AXLE[1:]), 1.48, Y, "gloss", 14)
        if m.lod != 2:
            # Raised beading on the outside only, clear of the roller.
            rim = [bed(a+side*1.16, b, h) for a, b, h in spine[1:]]
            m.sweep(rim, clip_rect(.24, .56), X, "gloss")
            m.round(bed(x+side, *AXLE[1:]), bed(x+side*1.36, *AXLE[1:]), 1.09, Y, "brass", 12)
    plate(m, 0, 8.78, 4.88, 22.12, 6.89, 1.31, 1.33, "body")
    plate(m, 0, 8.78, 6.17, 20.7, 5.86, .22, 1.01, "gloss")
    plate(m, 0, 16.8, .04, 21.86, 3.8, 4.25, .95, "body")
    # The rear cover houses the drive. The sheet stops just short of it.
    if m.lod != 2:
        plate(m, 0, 16.8, 4.27, 20.89, 3.29, .31, .61, "gloss")
        for v in range(7):
            band(m, (-6.25+v*2., 15.85, 4.58), (-6.25+v*2., 17.83, 4.58),
                 .63, .13, "tyre", .04)
        plate(m, -4.56, 8.91, 6.39, 8.88, 2.56, .11, .12, "brass")
        # Manufacturer's plate. It lies flat under the spindle flange.
        decal(m, -4.56, 8.91, 6.50, 8.61, 2.35, "serial", .024)
    m.round(bed(3., 7.86, 6.35), bed(3., 7.86, 6.82), 1.71, X, "brass", 16)
    if m.lod == 0:
        m.round(bed(3., 7.86, 6.8), bed(3., 7.86, 7.15), 1.38, X, "gloss", 16)


def platen(m):
    m.section("punch.die")
    a = 3.0
    b = 7.86
    plate(m, a, b, LIFT+.143, 11.49, 4.4, .47, .22, "pad")
    plate(m, a, b, LIFT+.59, 11.88, 4.77, .64, .44, "nickel")
    plate(m, a, b, LIFT+1.16, 9.45, 4.32, .76, .44, "gloss")
    m.round(bed(a, b, LIFT+1.8), bed(a, b, LIFT+7.71), 1.045, X, "nickel", 16)
    # The red witness moves with the shaft, disappearing into its sleeve.
    m.round(bed(a, b, LIFT+5.75), bed(a, b, LIFT+7.17), 1.105, X, "witness", 16)
    m.round(bed(a, b, LIFT+7.23), bed(a, b, LIFT+7.7), 1.49, X, "tyre", 16)
    if not m.lod:
        m.round(bed(a, b, LIFT+7.68), bed(a, b, LIFT+7.87), 1.31, X, "gloss", 16)


def rolls(m):
    m.section("axle.drive")
    _, v, h = AXLE

    def reel(a, b, r, mat):
        m.round(bed(a, v, h), bed(b, v, h), r, Y, mat, 16)

    reel(-12.05, 12.05, .423, "nickel")
    for side in (-1, 1):
        reel(side*6.1, side*8.64, RADIUS, "tyre")
        if m.lod != 2:
            reel(side*5.7, side*6.12, .78, "brass")
            reel(side*8.61, side*8.98, .79, "nickel")
            reel(side*11.8, side*12.34, .63, "nickel")
            m.box((side*12.33, *bed(0, v, h)[1:]), (.082, .87, .144), "tyre")
    if not m.lod:
        reel(-4.5, -3.92, .498, "witness")


def decal(m, x, y, z, w, h, key, thick):
    # A thin folded card. Map +U to the passenger's right, +V down.
    ps = clip_rect(w, h)
    m.skin([[Vector(bed(x+u, y+v, q)) for u, v in ps] for q in (z-thick, z)], key)
    m.charts[-1] = key, [uv(key, u/w+.5, .5-v/h) for u, v in ps]
    for slot in range(-6, -2):
        m.charts[slot] = key, [uv(key, a, b) for a, b in
                               ((.12, .03), (.96, .03), (.96, .05), (.12, .05))]


def paper(m):
    m.section("file.paper")
    decal(m, 0, -1.1, .144, 18., 9., m.name, .081)


def export(m, folder, axes):
    m.flush()
    out = [skeleton([0])+"triangles"]
    total = 0
    for obj in m.objects:
        token = obj.name[len(m.name)+1:].split(".")[0]
        bone = next(i for i, joint in enumerate(BONES) if joint[0] == token)
        mesh = obj.data
        mesh.calc_loop_triangles()
        tex = mesh.uv_layers[0].data
        normals = [q.vector.copy() for q in mesh.corner_normals]
        for tri in mesh.loop_triangles:
            if tri.area < 1.e-6:
                raise ValueError(f"Degenerate {obj.name} at {tri.center}")
            out.append(m.name if m.name in CARDS else NAME)
            for i, j in zip(tri.vertices, tri.loops, strict=True):
                normal = normals[j]
                co = mesh.vertices[i].co
                if tri.normal.dot(normal) < .04:
                    raise ValueError(f"Normal in {obj.name} at {co}")
                if not (-12.6 < co.x < 12.6 and -7.31 < co.y < 20.1 and -.001 < co.z < 14.6):
                    raise ValueError(f"Check ledge and clerk clearance at {co}")
                out.append("%d %.6f %.6f %.6f %.6f %.6f %.6f %.6f %.6f" %
                           (bone, *co, *normal, *tex[j].uv))
            total += 1
        obj.parent = axes[bone]
        obj.matrix_parent_inverse = axes[bone].matrix_world.inverted()
    (folder/(m.name+".smd")).write_text("\n".join(out+["end", ""]), encoding="ascii", newline="\n")
    return total


def create(folder):
    bpy.ops.wm.read_factory_settings(use_empty=True)
    scene = bpy.context.scene
    shop.uv = chart
    scene.name = "West Station | Housing"
    for name, rgb in {**COLOUR, **dict.fromkeys(CARDS, (206, 195, 163))}.items():
        mat = bpy.data.materials.new("west_"+name)
        mat.diffuse_color = (*(c/255 for c in rgb), 1.)
    axes = []
    for name, parent, pos in BONES:
        axle = bpy.data.objects.new(name, None)
        scene.collection.objects.link(axle)
        if parent >= 0:
            axle.parent = axes[parent]
        axle.location = pos
        axle.empty_display_size = .41
        axes.append(axle)
    bpy.context.view_layer.update()
    counts = {}
    for i, name in enumerate(("press", "press_1", "press_2", *CARDS)):
        m = Work(scene.collection, name, 0 if name in CARDS else i)
        if name in CARDS:
            paper(m)
            m.collection.hide_viewport = m.collection.hide_render = name != CARDS[0]
        else:
            deck(m)
            carriage(m)
            platen(m)
            rolls(m)
        counts[name] = export(m, folder, axes)
    scene.frame_start, scene.frame_end = 1, FRAMES+1
    scene.render.fps = FPS
    for f in range(FRAMES+1):
        for hub, (pt, a) in zip(axes[1:], pose(f)[1:], strict=True):
            hub.location, hub.rotation_euler.x = pt, a
            hub.keyframe_insert(data_path="location", frame=f+1)
            hub.keyframe_insert(data_path="rotation_euler", index=0, frame=f+1)
    for label, f in (("Draw", 1), ("Imprint", CONTACT), ("Eject", 21)):
        scene.timeline_markers.new(label, frame=f+1)
    scene.frame_set(1)
    for area in bpy.context.screen.areas:
        if area.type == "VIEW_3D":
            view = area.spaces.active
            view.region_3d.view_distance = 44
            view.region_3d.view_location = (0, 4, 4)
            view.shading.color_type = "MATERIAL"
            view.overlay.show_floor = False
    bpy.context.preferences.filepaths.save_version = 0
    bpy.ops.wm.save_as_mainfile(filepath=str(folder/(NAME+".blend")), compress=True)
    (folder/"cutlist.json").write_text(json.dumps(counts, indent=2)+"\n", encoding="ascii")


if __name__ == "__main__":
    args = sys.argv[sys.argv.index("--")+1:] if "--" in sys.argv else sys.argv[1:]
    create(Path(args[0]))
