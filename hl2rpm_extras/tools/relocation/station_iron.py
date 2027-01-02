"""Author station joinery in Blender. One drawing unit is one Hammer unit.

The profiles use their actual spring points and offsets from the wall,
so the joinery fits the same masonry inside and out. Each member group
is a separate editable Blender object. StudioMDL sees the triangulated
Blender loops with per-corner normals and the first UV map.
"""
from __future__ import annotations

import json
from math import cos, sin, pi, radians, sqrt
from pathlib import Path
import sys

import bpy
import bmesh
from mathutils import Vector

sys.path.insert(0, str(Path(__file__).resolve().parent))
from foundry import SURFACES, PROFILES, COMPOUND_HULLS
import issue_display

REST = 'version 1\nnodes\n0 "root" -1\nend\nskeleton\ntime 0\n0 0 0 0 0 0 0\nend\n'
X, Y, Z = Vector((1, 0, 0)), Vector((0, 1, 0)), Vector((0, 0, 1))
IRON, EDGE, STONE, ZINC, TIN = "oxidised", "enamel", "cutstone", "zinc", "tin"
PLINTH, WOOD = "socle", "walnut"
COLOUR = {**{"signal_"+name: rgb for name, rgb in zip(issue_display.PANELS,issue_display.COLOUR)},
          "paste": (.64,.60,.49), "cab_note": (.81,.71,.48),
          "slips": (.39, .46, .54),
          "booking_oak": (.16,.076,.046), "ferrule": (.48,.31,.126),
          "opal": (.97,.84,.68), "porcelain": (.83,.78,.62),
          "press_notes": (.72,.69,.58),
          "press_page": (.75,.71,.64), "press_cream": (.74,.71,.63), "press_red": (.65,.24,.13),
          "weighbill": (.7, .66, .52),
          "transfer": (.028, .163, .124), "casein": (.7,.68,.61), "linden": (.17,.32,.26),
          "ticking": (.67,.57,.39), "homespun": (.16,.19,.36), "workcoat": (.04,.11,.18),
          "bottle_glass": (.088,.15,.09), "pressed_tin": (.45,.09,.04),
          "mandate": (.08,.25,.19), "menders": (.73,.704,.619),
          "pest_render": (.58,.52,.37), "pest_glass": (.13,.11,.10), "verdigris": (.16,.35,.34),
          "north_light": (.19,.23,.25),
          "rose_plaster": (.42,.19,.14), "limewash": (.70,.67,.61), "bath_glass": (.15,.22,.25),
          "rill": (.46,.63,.75), "bowser": (.58,.54,.45), "well_blue": (.049,.17,.309), "mill_red": (.354,.088,.059), "roll_iron": (.37,.37,.34),
          "earthenware": (.51,.15,.071), "keeper_brick": (.33,.108,.072),
          "aggregate": (.57,.56,.53), "potting": (.25,.19,.1), "cab_oak": (.39,.27,.14),
          "sleeper": (.28, .18, .09), "joinery": (.66, .61, .51),
          "wired": (.12, .13, .16), "shutter": (.32, .30, .26), "dispatch": (.75, .56, .21),
          "armour": (.12, .17, .23), "bird": (.28, .19, .12), "herald": (.46, .54, .61), "union": (.65, .67, .21),
          "dressing": (.72, .706, .63), "newsprint": (.69, .645, .554), PLINTH: (.22, .21, .19), WOOD: (.20, .085, .042),
          IRON: (.10, .082, .072), EDGE: (.076, .103, .14),
          STONE: (.58, .47, .35), ZINC: (.136, .18, .21), TIN: (.16, .24, .24)}


def arc(n, a=0, b=2*pi):
    for j in range(n+1):
        yield a+(b-a)*j/n


def clip_rect(a, b, edge=0):
    a, b = a/2, b/2
    if not edge:
        return [(-a, -b), (a, -b), (a, b), (-a, b)]
    if edge >= min(a, b):
        raise ValueError((a, b, edge))
    return [(-a+edge, -b), (a-edge, -b), (a, -b+edge), (a, b-edge),
            (a-edge, b), (-a+edge, b), (-a, b-edge), (-a, -b+edge)]


def circle(r, n, angle=0):
    return [(r*cos(angle+2*pi*i/n), r*sin(angle+2*pi*i/n)) for i in range(n)]


def uv(mat, u, v, span_u, span_v):
    # UV for the oxidised plate must stay on the unpainted part of the
    # atlas. Its right quarter has white ladder stripes. Other maps tile.
    if mat in ("casein", "linden"):
        # A single board between mortar-dark cracks in woodwall050a.
        # Travel along the grain even on a bent or horizontal rail.
        return .231+.056*u/max(23.,span_u), .134+v/90.
    if mat == "cab_oak":
        return .291+.041*u/max(18.,span_u), .087+v/119.
    if mat == "workcoat":
        return .124+.071*u/max(span_u,14),.469-.083*v/max(span_v,14)
    if mat == "ticking":
        return .026+.719*v/max(82.,span_v),.035+.921*u/max(77.,span_u)
    if mat == "homespun":
        return u/22.,v/22.
    if mat == IRON:
        return .037 + .615*u/max(80., span_u), .041 + .908*v/max(120., span_v)
    if mat == EDGE:
        return v/70., .14+.67*u/max(17., span_u)
    if mat == "rill":
        return u/max(1.,span_u), -v/17.
    if mat == "bowser":
        # The riveted sheet occupies the left of the cooling tank atlas.
        # Index around the circumference from the saddle, behind the sill.
        return .022+.56*u/max(178.,span_u), .015+.908*v/max(129.,span_v)
    if mat == "well_blue":
        # Narrow, chipped panel of the blue door. Stay off its mortise,
        # plate and black border. Map the high wear to the foot of a post.
        return .084+.564*u/max(28.,span_u), .976-.80*v/max(41.,span_v)
    if mat == "newsprint":
        # Cut the covers from a used sheet. Edges stay on the narrow
        # columns of type, away from the two photographs.
        return .054+.60*u/max(46., span_u), .331+.31*v/max(13., span_v)
    if mat == "press_cream":
        return .075+.85*u/max(243.,span_u), .06+.86*v/max(118.,span_v)
    if mat == "press_red":
        return .12+.73*u/max(54.,span_u), .17+.69*v/max(48.,span_v)
    if mat == "opal":
        return .30+.40*u/max(1.,span_u), .28+.44*v/max(1.,span_v)
    if mat in ("porcelain", "ferrule"):
        return .14+.66*u/max(9.,span_u), .11+.72*v/max(24.,span_v)
    if mat == "booking_oak":
        # Unbroken field inside the stile of the stock cupboard.
        return .061+.146*u/max(24., span_u), .065+.422*v/max(58.,span_v)
    if mat == WOOD:
        # Rotate grain along each part. Sample the stained cupboard
        # door only, clear of the dark open shelves and drawer pulls.
        return .019 + .231*u/max(41., span_u), .05 + .563*v/max(69., span_v)
    size = 128. if mat != ZINC else 99.
    return u/size, v/size


def curve(points, steps):
    """Cubic Bezier with explicit tangents at the cast ends."""
    p, q, r, s = map(Vector, points)
    return [p*(1-t)**3 + q*(3*(1-t)**2*t) + r*(3*(1-t)*t**2) + s*t**3
            for t in (i/steps for i in range(steps+1))]


class Work:
    def __init__(self, parent, name, quality):
        self.lod, self.name = quality, name
        self.objects = []
        self.collection = bpy.data.collections.new(name)
        parent.children.link(self.collection)
        self.collection.hide_viewport = quality != 0
        self.collection.hide_render = quality != 0
        self.vertices, self.faces, self.charts = [], [], []
        self.group = "fabric"

    def section(self, name):
        self.flush()
        self.group = name

    def flush(self):
        if not self.faces:
            return
        label = self.name+"."+self.group
        mesh = bpy.data.meshes.new(label)
        mesh.from_pydata(self.vertices, [], self.faces)
        if mesh.validate(verbose=False):
            raise RuntimeError(f"Bad topology in {label}")
        mats = sorted(set(k for k, _ in self.charts))
        for key in mats:
            mesh.materials.append(bpy.data.materials["west_"+key])
        layer = mesh.uv_layers.new(name="Diffuse")
        for poly, (key, coords) in zip(mesh.polygons, self.charts, strict=True):
            poly.material_index = mats.index(key)
            for loop, (u, v) in zip(poly.loop_indices, coords, strict=True):
                layer.data[loop].uv = (u, 1.-v)
        # Smooth only around rolled members. Casting shoulders, ribs and
        # the outside of the cornice need distinct shading normals.
        bm = bmesh.new()
        bm.from_mesh(mesh)
        for f in bm.faces:
            f.smooth = self.lod != 3
        for e in bm.edges:
            if not e.is_manifold:
                raise ValueError(f"Open edge {label}")
            e.smooth = e.calc_face_angle() < radians(46)
        bm.to_mesh(mesh)
        bm.free()
        mesh.update()
        ob = bpy.data.objects.new(label, mesh)
        self.collection.objects.link(ob)
        self.objects.append(ob)
        self.vertices.clear()
        self.faces.clear()
        self.charts.clear()

    def skin(self, rings, mat, *, closed=False):
        size, start = len(rings[0]), len(self.vertices)
        if size < 3 or len(rings) < 2:
            raise ValueError("Need a closed section and at least two stations")
        run = [0.]
        for i, ring in enumerate(rings):
            if len(ring) != size:
                raise ValueError("Section count changed")
            self.vertices.extend(tuple(p) for p in ring)
            if i:
                run.append(run[-1]+sum((a-b).length for a, b in zip(ring, rings[i-1]))/size)
        if closed:
            run.append(run[-1]+sum((a-b).length for a, b in zip(rings[0], rings[-1]))/size)
        across = [0.]
        for i in range(size):
            across.append(across[-1]+sum((r[i]-r[(i+1) % size]).length for r in rings)/len(rings))
        def tex(i, j):
            return uv(mat, across[i], run[j], across[-1], run[-1])
        for j in range(len(run)-1):
            a, b = start+size*j, start+size*((j+1) % len(rings))
            for i in range(size):
                other = (i+1) % size
                self.faces.append((a+i, a+other, b+other, b+i))
                self.charts.append((mat, (tex(i, j), tex(i+1, j), tex(i+1, j+1), tex(i, j+1))))
        if closed:
            return
        for j in (0, len(rings)-1):
            pts = rings[j]
            u = (pts[1]-pts[0]).normalized()
            normal = u.cross(pts[2]-pts[0]).normalized()
            v = normal.cross(u)
            indices = list(range(size))
            if not j:
                indices.reverse()
            xs, ys = [p.dot(u) for p in pts], [p.dot(v) for p in pts]
            self.faces.append(tuple(start+size*j+i for i in indices))
            self.charts.append((mat, [uv(mat, xs[i]-min(xs), ys[i]-min(ys),
                                         max(xs)-min(xs), max(ys)-min(ys)) for i in indices]))

    def sweep(self, path, profile, ref, mat=IRON, *, closed=False):
        points = list(map(Vector, path))
        rings = []
        for j, p in enumerate(points):
            a = points[j-1] if j or closed else p
            b = points[(j+1) % len(points)] if j+1 < len(points) or closed else p
            t = (b-a).normalized()
            u = (ref-t*ref.dot(t)).normalized()
            if u.length < .99:
                raise ValueError(f"Section parallel to path in {self.name}.{self.group}")
            v = t.cross(u)
            rings.append([p+u*x+v*y for x, y in profile])
        self.skin(rings, mat, closed=closed)

    def beam(self, a, b, w, h, ref=Y, mat=IRON, edge=0):
        self.sweep([a, b], clip_rect(w, h, edge if self.lod == 0 else 0), ref, mat)

    def box(self, p, size, mat=IRON, edge=0):
        x, y, z = p
        w, d, h = size
        self.beam((x, y, z-h/2), (x, y, z+h/2), w, d, X, mat, edge)

    def round(self, a, b, r, ref=Y, mat=IRON, n=8):
        self.sweep([a, b], circle(r, (n, 6, 5, 8)[self.lod]), ref, mat)

    def turn(self, p, profile, mat=IRON, n=16, angle=0, axes=(X, Y, Z)):
        u, v, up = axes
        centre = Vector(p)
        self.skin([[centre+up*z+u*x+v*y for x, y in circle(r, n, angle)] for z, r in profile], mat)

    def hoop(self, p, radius, thickness, ref=Y, mat=IRON, n=20, *, depth=2):
        horizontal = ref.cross(Z)
        pts = [Vector(p)+horizontal*x+Z*y for x, y in circle(radius, n)]
        self.sweep(pts, clip_rect(depth, thickness), ref, mat, closed=True)

    def export(self, folder):
        self.flush()
        count = 0
        with (folder/(self.name+".smd")).open("w", encoding="ascii", newline="\n") as out:
            out.write(REST+"triangles\n")
            for ob in self.objects:
                mesh = ob.data
                mesh.calc_loop_triangles()
                layer = mesh.uv_layers[0].data
                # StudioMDL finds disconnected convex pieces by welded
                # vertex index. UV seams or split normals in the collision
                # SMD separate each face and force a single hull instead.
                weld = self.lod == 3 and any(self.name == "west_"+k+"_phys" for k in COMPOUND_HULLS)
                norms = [q.vector.copy() for q in mesh.corner_normals]
                for tri in mesh.loop_triangles:
                    if tri.area < 1e-6:
                        raise ValueError(f"Degenerate triangle in {ob.name} at {tri.center}")
                    out.write(mesh.materials[tri.material_index].name+"\n")
                    for v, loop in zip(tri.vertices, tri.loops):
                        normal = mesh.vertices[v].normal if weld else norms[loop]
                        texcoord = (0., 0.) if weld else layer[loop].uv
                        if tri.normal.dot(normal) < .08:
                            raise ValueError(f"Bad normal in {ob.name} at {tri.center}")
                        out.write("0 %.6f %.6f %.6f %.6f %.6f %.6f %.6f %.6f\n" %
                                  (*mesh.vertices[v].co, *normal, *texcoord))
                    count += 1
            out.write("end\n")
        return count



def porch(m):
    """Shoe, fluted shaft, three cast brackets. Origin on floor at the axis."""
    q = m.lod
    if q == 3:
        m.turn((0, 0, 0), [(0, 15.6), (20, 15.6), (175, 5.3), (185, 4.1)],
               n=8, angle=pi/8)
        return
    m.section("stone shoe")
    m.turn((0, 0, 0), ([(0, 16.25), (3, 16.25), (5, 14), (18, 14),
                         (18.8, 15), (21.5, 15), (23, 12)]
                        if q < 2 else [(0, 15), (21, 15), (23, 12)]),
           STONE, 8, pi/8)
    m.section("casting")
    high = [(23, 11.7), (25, 11.7), (26, 10), (28, 9), (30, 8),
            (46, 7.25), (49, 6), (51, 6), (52, 7), (54, 7),
            (55, 5.6), (61, 5.3), (121, 4.5), (123, 5.1), (126, 5.1),
            (127, 6.6), (130, 6.6), (131, 5.6), (168, 5.6), (170, 7),
            (172, 7), (173, 8.3), (175, 8.3), (178, 10), (179, 11),
            (181, 11)]
    med = [high[i] for i in (0, 1, 4, 5, 9, 11, 12, 15, 17, 18, 23, 25)]
    low = [(23, 10), (52, 6.4), (131, 5.2), (171, 5.8), (181, 11)]
    m.turn((0, 0, 0), (high, med, low)[q], n=(20, 12, 8)[q])
    m.box((0, 0, 183), (22.5, 22.5, 4), EDGE, 2)
    if not q:
        m.section("flutes")
        for x, y in circle(1, 10):
            m.round((x*5.2, y*5.2, 55), (x*4.5, y*4.5, 124), .68, n=6)
        for x, y in circle(10.25, 4, pi/4):
            m.turn((x, y, 25), [(0, 1), (1.1, 1), (1.4, .7)], EDGE, 6)
    for number, d in enumerate((-X, X, Y), 1):
        m.section(f"console {number}")
        def p(u, z):
            return d*u+Z*z
        ref = Z.cross(d)
        steps = (14, 9, 5)[q]
        ribs = [p(59-52*cos(t), 129+52*sin(t)) for t in arc(steps, 0, pi/2)]
        m.sweep(ribs, clip_rect(5.4, 4.2, .65 if q == 0 else 0), ref)
        m.beam(p(6.6, 127), p(6.6, 179), 7, 4.8, ref, edge=.65)
        m.beam(p(9, 182.8), p(65, 182.8), 9, 4.35, ref, edge=.65)
        if q < 2:
            m.hoop(p(17.2, 171.5), 8.25, 2.8, ref, EDGE, (18, 10)[q], depth=4)
        if not q:
            m.sweep(ribs, clip_rect(6.65, 1.2), ref, EDGE)
            m.beam(p(8.1, 180.4), p(11.7, 177.3), 3, 4, ref)
            for u, z in [(7.1, 132), (7.1, 152), (39, 182.6), (61, 182.6)]:
                m.round(p(u, z)-ref*4.85, p(u, z)+ref*4.85, 1.08, Z, EDGE)


def marquise(m):
    """Glazed tile canopy and rolled gutter on an open web of I-joists."""
    q = m.lod
    # Elevation at the bottom of the sheet.
    def h(v):
        return 204+(v+232)*.105
    m.section("rafters")
    for y in (-203, -44):
        z = h(y)-7
        m.box((0, y, z-1), (486, 5, 12), IRON)
        if q < 2:
            m.box((0, y, z+6), (489, 12, 2), EDGE)
            m.box((0, y, z-8), (489, 13, 2), EDGE)
        if y == -203:
            for x in (-159, 159):
                m.box((x, y, (185+z-9)/2), (18, 18, z-194), IRON, 1.3)
        else:
            for x in (-159, 159):
                m.beam((x, -52, z-9), (x, -24, z-24), 15, 8, X, IRON)
                m.box((x, -29, z-6), (19, 9, 43), IRON)
    # The transverse wall plate ties back to the masonry behind the cornice.
    m.box((0, -15, 215), (489, 30, 17), EDGE, 1)
    m.section("roof and seams")
    m.beam((0, -232, h(-232)+1.6), (0, -26, h(-26)+1.6), 490, 3.2, X, TIN)
    for x in (-242, -159, -80, 0, 80, 159, 242):
        if q == 2 and x not in (-242, 242):
            continue
        m.beam((x, -233, h(-233)-3), (x, -27, h(-27)-3), 4, 6, X, IRON)
        if q < 2:
            m.beam((x, -233, h(-233)-7), (x, -27, h(-27)-7), 9, 2, X, EDGE)
        if not q:
            for offset in (0, 40):
                if x+offset < 245:
                    m.beam((x+offset, -232, h(-232)+4), (x+offset, -26, h(-26)+4), 1.5, 2, X, IRON)
    # Under the edge of the roof is a shallow scallop moulding.
    m.section("valance")
    m.box((0, -231, 198), (501, 9, 18), IRON, 1.5)
    m.box((0, -232, 208.7), (504, 14, 3.4), EDGE, 1.3)
    m.box((0, -232, 187), (503, 11, 4), EDGE)
    if q < 2:
        m.round((-252, -239, 205), (252, -239, 205), 4, Z, EDGE, 12)
        for s in (-1, 1):
            x = s*246
            m.beam((x, -233, h(-233)-2), (x, -28, h(-28)-2), 6, 15, X, IRON)
            m.beam((x, -232, h(-232)+6), (x, -27, h(-27)+6), 11, 3, X, EDGE)
            if q == 0:
                for i in range(6):
                    cx = s*(121+23*i)
                    path = [(cx+11.5*cos(a), -231, 186-7.5*sin(a))
                            for a in arc(8, 0, pi)]
                    m.sweep(path, clip_rect(5, 2.4), Y, EDGE)
    # Old enamel tablet fixed in front of the gutter.
    m.section("name plate")
    m.box((0, -244, 199), (222, 4, 37), IRON, 1.4)
    if q < 2:
        for z in (181.5, 216.5):
            m.box((0, -246.5, z), (225, 5, 2), EDGE)
        for x in (-110, 110):
            m.box((x, -246.5, 199), (2, 5, 33), EDGE)
        for x in (-89, 89):
            m.box((x, -239, 195), (4, 8, 12))


def fan(m, half):
    """Fan and opening lights. The origin sits on the sill plane at z=0."""
    q = m.lod
    base, rise = 118, 48
    m.section("transom")
    m.box((0, -4.5, 116), (half*2, 8.4, 6), IRON, .8)
    bays = ((-87, 87),) if half == 87 else ((-112, -57), (57, 112))
    bottom = 49 if half == 87 else 32
    for a, b in bays:
        for x in (a+2, b-2):
            m.box((x, -4, (113+bottom)/2), (4, 7, 113-bottom), IRON, .7)
        count = 6 if half == 87 else 2
        for i in range(1, count):
            x = a+(b-a)*i/count
            m.box((x, -3, (113+bottom)/2), (4.75 if not x else 2.65, 5, 113-bottom), IRON, .55)
        if q < 2:
            m.box(((a+b)/2, -3.45, 86), (b-a-7, 6.45, 3.5), IRON, .5)
            m.box(((a+b)/2, -3.45, bottom+1.7), (b-a-7, 6.45, 3.4), IRON)
        if not q:
            for i in range(1, count):
                x = a+(b-a)*i/count
                m.box((x, -6.25, 86), (5.75, 2.1, 5.9), EDGE, .7)
                m.round((x, -7.3, 86), (x, -7.9, 86), .9, Z, EDGE, 6)
    m.section("fanlight")
    # Keep the outer rail on all twelve chords of the stone opening.
    rail = [(round(half*cos(t))-cos(t)*2.25, -4., base+round(rise*sin(t))-sin(t)*2.25)
            for t in arc(12, 0, pi)]
    m.sweep(rail, clip_rect(6, 4.9, .7 if not q else 0), Y, IRON)
    n = (6, 6, 4)[q]
    for t in list(arc(n, 0, pi))[1:-1]:
        m.beam((13*cos(t), -3.5, 118+8*sin(t)),
               ((half-3)*cos(t), -3.5, 118+(rise-3)*sin(t)),
               4.5, 2.6, Y, edge=.5)
    m.sweep([(14*cos(t), -4.3, 118+9*sin(t))
             for t in arc((14, 10, 6)[q], 0, pi)], clip_rect(6, 3), Y)
    if not q:
        m.sweep([(.73*half*cos(t), -2.4, 118+30*sin(t)) for t in arc(20, 0, pi)],
                clip_rect(2.4, 1.65), Y, EDGE)
        m.turn((0, -8.7, 117), [(0, 3.8), (.8, 3.8), (1.65, 2.45),
                                (2, 2.45)], EDGE, 14, axes=(X, Z, -Y))
        for x in (-half+4, half-4):
            m.box((x, -8.45, 116), (8.6, 1.8, 8), EDGE, .8)


def baluster(m):
    """One eight-picket bay. Closed ends meet over a paired standard."""
    q = m.lod
    if q == 3:
        m.box((0, 0, 22), (192, 5, 44))
        return
    m.section("handrail")
    m.beam((-96, 0, 42), (96, 0, 42), 5, 3.5, Y, EDGE, .89)
    m.beam((-96, 0, 6.5), (96, 0, 6.5), 3, 3.2, Y)
    for x in (-92, 0, 92):
        profile = [(0, 3.5), (3.6, 3.5), (5, 2.5), (10, 2.5), (11, 1.8),
                   (34, 1.8), (36, 2.6), (38, 2.6), (40.4, 2.2)]
        if q:
            profile = [(0, 3.2), (7, 2.25), (40.45, 2.0)]
        m.turn((x, 0, 0), profile, IRON, (10, 7, 5)[q])
        if q < 2:
            m.turn((x, 0, 43.5), [(0, 2), (1.6, 2.4), (3.5, 1)], EDGE, 7)
    m.section("pickets")
    for side in (-1, 1):
        for i in range(1, 5):
            x = i*18.4*side
            m.box((x, 0, 24), (1.95, 2.6, 33))
        if q < 2:
            for i in range(5):
                x = (i+.5)*18.4*side
                if not q:
                    m.hoop((x, 0, 31.9), 7.85, 1.57, Y, IRON, 12, depth=1.7)
                else:
                    m.hoop((x, 0, 31.9), 7.9, 1.8, Y, IRON, 6, depth=1.7)


def latch(m):
    """Two bent steel bars, lock escutcheon and a foot plate on each leaf."""
    q = m.lod
    for x in (-6, 6):
        m.section("pull left" if x < 0 else "pull right")
        m.box((x, -.65, 51), (5.4, 1.3, 25), EDGE, .62)
        path = [(x, -1, 43), (x, -4, 43), (x, -5.4, 44.5), (x, -5.4, 58),
                (x, -4, 59.5), (x, -1, 59.5)]
        m.sweep(path, circle(1.15, (10, 6, 4)[q]), X, "ferrule")
        m.box((x*4, -.4, 7.25), (44.5, .8, 9.5), EDGE)
        if q < 2:
            for z in (43, 59.5):
                m.turn((x, -1, z), [(0, 1.9), (.9, 1.9), (1.35, 1.15)],
                       "ferrule", 10 if not q else 6, axes=(X, Z, -Y))
        if not q:
            for z in (40.25, 62):
                m.round((x, -1.24, z), (x, -1.58, z), .44, X, IRON, 6)
            for u in (-20, 0, 20):
                m.round((x*4+u, -.8, 8), (x*4+u, -1.14, 8), .65, X, IRON, 6)
    if q == 0:
        m.turn((6, 0, 35), [(0, 2.5), (1, 2.5), (1.5, 1.9)], EDGE, 10, axes=(X, Z, -Y))
        m.box((6, -1.6, 35), (.5, .3, 2.62), IRON)


def return_rail(m):
    """The short flight from the promenade down to each street return."""
    q = m.lod
    if q == 3:
        # One closed, sloped slab. No catch points between picks.
        side = [(-3, 1), (102, -42), (115, -42), (115, 2),
                (12, 46), (-3, 46)]
        m.skin([[Vector((x, y, z)) for x, z in side] for y in (3.1, -3.1)], IRON)
        return
    m.section("end standards")
    for x, z in ((0, 0), (112, -42)):
        profile = [(0, 4.1), (5, 4.1), (7, 3), (12, 2.8), (13, 2),
                   (35, 2), (37, 3), (41, 3), (46, 3), (49, 4), (51, 4), (54, 1.2)]
        if q == 2:
            profile = [(0, 3.3), (42, 2.5), (50, 3.4), (54, 1.2)]
        m.turn((x, 0, z), profile, IRON, (12, 8, 5)[q])
    m.section("handrail")
    path = [(0, 0, 43), (5, 0, 43), (11, 0, 42.5),
            (101, 0, 1.5), (107, 0, 1), (112, 0, 1)]
    m.sweep(path, clip_rect(5.5, 4, .95 if not q else 0), Y, EDGE)
    m.sweep([Vector(p)-Z*34 for p in path], clip_rect(3, 2.7), Y, IRON)
    for x in (17, 30, 43, 56, 69, 82, 95):
        h = 42.5-(x-11)*41/90
        m.box((x, 0, h-17), (2.1, 2.75, 33))
        if q < 2:
            m.box((x, 0, h-12), (3.3, 4, 4.5), EDGE, .65)
    if not q:
        for x in (23.5, 36.5, 49.5, 62.5, 75.5, 88.5):
            h = 42.5-(x-11)*41/90
            m.hoop((x, 0, h-9), 5.4, 1.6, Y, IRON, 10, depth=2.3)


def lantern(m):
    """Octagonal belvedere, standing seams, finial and ventilators."""
    q = m.lod
    m.section("drum")
    # The flat of the octagon follows the street, not the diagonal.
    drum = [(0, 51), (8, 51), (15, 47), (18, 47), (20, 44),
            (67, 44), (72, 48), (76, 48), (78, 51), (82, 51)]
    if q == 2:
        drum = [(0, 51), (16, 45), (69, 45), (82, 51)]
    m.turn((0, 0, 0), drum, STONE, 8, pi/8)
    # One dark ventilation opening per face. Light reveals the jambs
    # and picks up the edge of the eyebrow above each louvre.
    for x, y in circle(1, 8):
        f = X*x+Y*y
        d = Z.cross(f)
        def p(u, v, z):
            return d*u+f*v+Z*z
        m.beam(p(0, 42, 21), p(0, 42, 62), 21, 2.75, d, IRON)
        if q < 2:
            for side in (-1, 1):
                m.beam(p(side*12, 42, 20), p(side*12, 42, 60), 4, 6, d, STONE)
            m.sweep([p(12*cos(t), 42, 59+7*sin(t)) for t in arc(6, 0, pi)],
                    clip_rect(6, 4.2), f, STONE)
            if q == 0:
                for height in (27, 35, 43, 51):
                    m.beam(p(-10, 44, height), p(10, 44, height), 3.4, 3.5, f, ZINC)
    m.section("lead crown")
    # Concave skirt with a convex, gently pointed cap above the break.
    high = [(82, 54), (86, 54), (89, 51), (94, 48.3), (99, 47.3),
            (104, 47.6), (110, 48), (119, 46.7), (128, 44.1), (137, 40.2),
            (146, 34.8), (155, 27.5), (163, 18), (169, 9), (172, 6)]
    medium = [high[k] for k in (0, 1, 3, 5, 6, 8, 10, 11, 13, 14)]
    low = [high[k] for k in (0, 4, 7, 10, 14)]
    m.turn((0, 0, 0), (high, medium, low)[q], ZINC, (24, 16, 8)[q], pi/8)
    if q < 2:
        for x, y in circle(1, 8, pi/8):
            f = X*x+Y*y
            m.sweep([f*r+Z*z for z, r in (high, medium)[q][1:]],
                    clip_rect(3.6, 4.2), Z.cross(f), TIN)
    m.section("finial")
    top = [(172, 7.6), (175, 7.6), (176, 4), (180, 4), (183, 6.5),
           (187, 7), (191, 5.7), (194, 2.65), (205, 2.3), (222, .5)]
    m.turn((0, 0, 0), (top, top[::2]+[top[-1]], [top[0], top[7], top[-1]])[q],
           IRON, (10, 8, 6)[q])


def dormer(m):
    """Stone cartouche with oculus to the clerks' attic."""
    q = m.lod
    m.section("shoulders")
    m.box((0, 0, 5), (182, 47, 10), STONE, 2)
    m.box((0, 1, 13), (177, 44, 6), ZINC)
    m.box((0, 0, 28), (106, 38, 24), STONE, 3)
    m.turn((0, 18, 40), [(0, 51), (38, 51)], STONE,
           (28, 18, 12)[q], axes=(X, Z, -Y))
    m.turn((0, -19, 49), [(0, 26), (2, 26)], IRON,
           (20, 14, 10)[q], axes=(X, Z, -Y))
    m.hoop((0, -22, 49), 26.7, 7, Y, STONE, (24, 16, 10)[q], depth=9)
    m.sweep([(51*cos(t), -19, 40+51*sin(t)) for t in arc((18, 12, 7)[q], 0, pi)],
            clip_rect(19, 8, 1.5 if not q else 0), Y, STONE)
    for s in (-1, 1):
        pts = curve([(s*85, -17, 20), (s*60, -17, 21),
                     (s*65, -17, 55), (s*46, -17, 62)], (9, 6, 3)[q])
        m.sweep(pts, clip_rect(18, 14), Y, STONE)
        if q < 2:
            m.hoop((s*78, -25, 25), 7.2, 4.8, Y, STONE, 10, depth=6)
            for x in (0, 13*s):
                if not x and s == 1:
                    continue
                half = sqrt(24**2-x*x)
                m.beam((x, -22, 49-half), (x, -22, 49+half), 3, 2, Y, TIN)
        if not q:
            m.turn((s*78, -25, 25), [(0, 4), (5, 4)], STONE, 8, axes=(X, Z, -Y))
    if not q:
        m.beam((-24, -22.8, 49), (24, -22.8, 49), 3.7, 2, Y, TIN)
        m.box((0, -23, 87), (13, 16, 21), STONE, 1.8)
        m.turn((0, 0, 91), [(0, 9), (6, 9), (7, 6), (11, 6),
                            (15, 9), (21, 9), (27, 4)], STONE, 12)


def loge(m):
    """The middle three bays of the vestibule pavilion share an open loggia."""
    q = m.lod
    m.section("arcade")
    m.box((0, 3, 4), (190, 52, 8), STONE, 1.7)
    m.box((0, 2, 113), (190, 53, 14), STONE, 1.5)
    for x in (-93, -31, 31, 93):
        n = (12, 9, 6)[q]
        profile = [(8, 7.5), (13, 7.5), (17, 5.25), (21, 5), (69, 4),
                   (71, 5.3), (73, 5.3), (77, 7.4)]
        m.turn((x, -7, 0), profile if q < 2 else [(8, 6), (69, 4.4), (77, 7.4)], STONE, n)
        m.box((x, -7, 79), (15, 16, 4), STONE, 1.5)
        if not q:
            m.turn((x, -7, 17), [(0, 5.25), (1, 6.35), (2.25, 5.45)], STONE, n)
    for x in (-62, 0, 62):
        m.sweep([(x+31*cos(t), -7, 80+29*sin(t)) for t in arc((12, 9, 6)[q], 0, pi)],
                clip_rect(15, 11.6, 1.25 if not q else 0), Y, STONE)
        if q < 2:
            m.box((x, -14, 105), (9.5, 10, 14), STONE, .8)
            m.sweep([(x+32*cos(t), -14.5, 80+30*sin(t)) for t in arc((12, 9)[q], 0, pi)],
                    clip_rect(4, 4), Y, STONE)
    m.section("balustrade")
    m.box((0, -17, 40), (192, 11, 5), STONE, 1.7)
    m.box((0, -17, 10), (193, 12, 4), STONE)
    for x in (-93, -31, 31, 93):
        m.box((x, -17, 24.75), (10, 11, 25.5), STONE, .9)
    for u in (-62, 0, 62):
        for dx in (-18, -6, 6, 18):
            x = u+dx
            if q < 2:
                profile = [(12, 4.3), (15, 4.3), (17, 3), (19, 3.9), (22, 4.45),
                           (25, 3.9), (31, 2.1), (34, 2.3), (35, 4.15), (38, 4.15)]
                m.turn((x, -17, 0), profile if not q else profile[::2]+[profile[-1]], STONE, 8 if not q else 6)
            else:
                m.box((x, -17, 24.75), (6, 6.5, 25.5), STONE)


def apron(m):
    """West gable in front of the smoke glass. Coordinates from sill."""
    q = m.lod
    m.section("gable iron")
    def height(x):
        return 448-abs(x)*257/448
    # Double angles below the eaves and pitched head.
    for s in (-1, 1):
        m.beam((0, -9, 446), (s*454, -9, 186), 20, 14, Y, IRON)
        m.beam((0, -9, 456), (s*455, -9, 195), 26, 6, Y, ZINC)
        if q < 2:
            m.beam((0, -19.5, 440), (s*452, -19.5, 181), 4.6, 4, Y, EDGE)
    m.box((0, -12, 5), (898, 22, 10), IRON)
    m.box((0, -9, 191), (896, 18, 9), IRON)
    for x in range(-392, 393, 112):
        z = height(x)-6
        m.box((x, -6, (z+10)/2), (9, 10.5, z-10), IRON)
        if q < 2:
            m.box((x, -12, (z+10)/2), (14, 3, z-10), EDGE)
            for h in (16, 187):
                m.box((x, -15, h), (19, 5, 13), IRON)
    # The arch meets the angle at the top of the two short outer lights.
    m.section("bowstring")
    pts = [(448*cos(t), -16, 91+268*sin(t)) for t in arc((40, 28, 18)[q], 0, pi)]
    m.sweep(pts, clip_rect(12, 11), Y, IRON)
    if q < 2:
        m.sweep([Vector(p)-Y*7 for p in pts], clip_rect(3, 15), Y, EDGE)
        for x in range(-336, 337, 112):
            h = 91+268*sqrt(1-(x/448)**2)
            m.box((x, -4, (h+height(x))/2), (5, 6, height(x)-h), IRON)
        if not q:
            for x in range(-336, 337, 112):
                for dx in (-55, 55):
                    m.beam((x, -6, 191), (x+dx, -6, 145), 5, 4, Y, IRON)
    m.section("station clock mount")
    m.box((0, -13, 315), (10, 13, 248), IRON)
    m.box((0, -18, 279), (7, 12, 133), IRON)
    m.turn((0, -20, 222), [(0, 36), (9, 36)], EDGE, (36, 24, 14)[q], axes=(X, Z, -Y))
    m.hoop((0, -30, 222), 35.6, 5.4, Y, IRON, (36, 24, 14)[q], depth=9)
    if q < 2:
        for s in (-1, 1):
            m.beam((0, -18, 280), (s*55, -18, 192), 6, 4, Y, EDGE)

def pier(m):
    """Concourse pier. The flat +Y bed receives the stock iron bracket.

    In section the bracket projects 48 units behind its origin between
    z=78 and 184. Keep the capital clear of that full bearing height.
    The cap widens on the three exposed sides only.
    """
    q = m.lod

    def course(stations, mat, *, bearing=False):
        rings = []
        for z, w, bevel in stations:
            front = min(13, w) if bearing else w
            pts = clip_rect(w*2, w+front, bevel)
            rings.append([Vector((x, y+(front-w)/2, z)) for x, y in pts])
        m.skin(rings, mat)

    if q == 3:
        course([(0, 19, 3), (17, 19, 3), (184, 13, 3)], STONE)
        return
    m.section("basalt plinth")
    foot = [(0, 19, 3), (4, 19, 3), (5.5, 17.5, 3), (16.5, 17.5, 3), (18, 16, 3)]
    course(foot if not q else [(0, 18, 3), (18, 18, 3)], PLINTH)
    m.section("base moulding")
    if q == 0:
        seat = [(18, 17, 3), (19, 18, 3), (21, 18, 3), (21.75, 16.75, 3),
                (22.5, 16.5, 3), (23.5, 14, 3), (26, 14, 3), (27, 13, 3)]
    else:
        seat = [(18, 17, 3), (21, 17, 3), (27, 13, 3)]
    course(seat, STONE)
    # Keep light samples on both sides of the player's eye line.
    m.section("ashlar stem")
    zs = ((27, 49, 70, 96, 126, 151, 164), (27, 62, 113, 164), (27, 164))[q]
    course([(z, 13, 3) for z in zs], STONE)
    m.section("capital and abacus")
    if not q:
        cap = [(164, 13, 3), (165, 14.25, 3), (166.5, 14.25, 3),
               (167, 13.75, 3), (169, 13.75, 3), (171, 14.5, 3),
               (174.5, 17.5, 3), (175, 18.5, 3), (177, 18.5, 3),
               (178, 17, 3), (179, 17, 3), (180, 20, 2), (184, 20, 2)]
    elif q == 1:
        cap = [(164, 13, 3), (169, 13, 3), (175, 18, 3),
               (179, 18, 3), (180, 20, 2), (184, 20, 2)]
    else:
        cap = [(164, 13, 3), (180, 20, 2), (184, 20, 2)]
    course(cap, STONE, bearing=True)


OAK = "booking_oak"


def jamb(m):
    """House joinery against the original 12 inch window partitions.

    The back is x=0, the front faces west. The advertising sign above
    and the ledge below have independent structural support.
    """
    q = m.lod
    m.section("jamb")
    # Half columns with a bronze heel where a wet forearm would rest.
    foot = [(42, 13, 11), (44, 13, 11), (45, 11, 10), (48, 11, 10), (49, 10, 9)]
    head = [(96, 10, 9), (97, 11, 10), (98, 11, 10), (99, 10.5, 10),
            (102, 11, 10), (104, 14, 11.5), (105, 14, 12), (107, 16, 13), (108, 16, 13)]
    def mould(path, mat):
        rings = []
        for z, deep, width in path:
            section = clip_rect(deep, width*2, 1.5 if q != 2 else 0)
            rings.append([Vector((x-deep/2, y, z)) for x, y in section])
        m.skin(rings, mat)
    mould(foot if q == 0 else [foot[0], foot[-1]], IRON)
    mould([(49, 10, 9), (96, 10, 9)], OAK)
    mould(head if q == 0 else [head[0], head[-1]], OAK)
    if q < 2:
        # Pair of turned beads framing the long field. Only the two
        # ends are pinned, to allow for the movement of the wood.
        for y in (-7, 7):
            m.round((-10, y, 49), (-10, y, 96), 1.05, Y, OAK)
            if not q:
                for z in (51, 94):
                    m.round((-11, y, z), (-11.51, y, z), .61, Y, "ferrule")
        m.box((-10.46, 0, 72.5), (.93, 8.5, 36), OAK, .25)
        if not q:
            m.turn((-11, 0, 91), [(0, 2.6), (.55, 2.6), (.74, 2), (1, 1.1)],
                   EDGE, 10, axes=(Z, Y, -X))

    m.section("ledger bracket")
    # Service ledge at x=-21, with a rounded corbel at each division.
    m.box((-6.1, 0, 21.5), (12.2, 17, 31), OAK, 1.5)
    if q != 2:
        shoulder = [(-20, 37), (-20, 35), (-19, 33), (-16, 31), (-13, 27), (-12.2, 22)]
        if q:
            shoulder = [shoulder[0], shoulder[2], shoulder[-1]]
        m.skin([[Vector((x, y, z)) for x, y in ((a, -6), (-10, -6), (-10, 6), (a, 6))]
                for a, z in reversed(shoulder)], OAK)
    if not q:
        for y in (-6, 6):
            m.round((-12.3, y, 9), (-12.3, y, 25), .81, Y, OAK)
        m.round((-19, 0, 34.8), (-20.6, 0, 34.8), 1.13, Y, IRON)


def teller(m):
    """One 136 HU bay. Behind the rail are either a blind or the clerk.

    The opening below the speaking grille is unbroken between y=+-29
    and from the ledge at 42 to the lower rail at 76.
    """
    q = m.lod
    m.section("apron panels")
    for side in (-1, 1):
        mid = side*29
        m.box((-3, mid, 21.5), (6, 58, 30.8), OAK)
        if q < 2:
            for z in (8, 35):
                m.beam((-7.4, mid-28, z), (-7.4, mid+28, z), 3.2, 3.5, X, OAK, .65)
            for y in (mid-26.5, mid+26.5):
                m.box((-7.27, y, 21.5), (3, 3, 23.5), OAK, .6)
        if not q:
            m.box((-6.53, mid, 21.5), (1.13, 45, 19), OAK, .5)
    m.section("screen")
    for side in (-1, 1):
        # A central pair of moulded stiles and two narrow sidelights.
        m.box((-4, side*32, 75), (7.8, 6, 66), OAK, .8)
        m.box((-2.9, side*52, 75), (6, 4, 66), OAK, .65)
        if q < 2:
            for z in (44, 77.6, 106):
                m.beam((-3, side*35, z), (-3, side*50, z), 5, 3.5, X, OAK, .5)
            if not q:
                m.box((-2.1, side*42.5, 75), (3, 1.4, 60), IRON, .28)
                m.beam((-3.3, side*35, 62), (-3.3, side*50, 62), 4, 1.7, X, IRON)
                m.round((-7.5, side*32, 43), (-7.5, side*32, 106), 1, Y, EDGE)
            for z in (44, 77.5):
                m.box((-4.75, side*32, z), (9.5, 7.25, 4), IRON, .6)
    m.beam((-4, -29, 77.5), (-4, 29, 77.5), 7, 3, X, OAK, .65)

    m.section("cast fan")
    # The smaller booking-office fan follows the rhythm of the entrance
    # but has a straight spring used to fix the sliding shutter guides.
    path = [(-4, 29*cos(t), 79+19*sin(t)) for t in arc((18, 12, 8)[q], 0, pi)]
    m.sweep(path, clip_rect(5.5, 3, .55 if not q else 0), X, OAK)
    for t in list(arc((8, 6, 4)[q], 0, pi))[1:-1]:
        m.beam((-4, 0, 79), (-4, 28*cos(t), 79+18*sin(t)),
               1.85, 1.35, X, IRON, .23)
    if q < 2:
        m.sweep([(-4, 12*cos(t), 79+8*sin(t)) for t in arc(10, 0, pi)],
                clip_rect(3, 1.8), X, EDGE)
        for side in (-1, 1):
            t = side*21
            m.hoop((-4, t, 100), 5.9, 1.5, X, IRON, (16, 8)[q], depth=3.5)
            m.round((-4, t, 106), (-4, t, 108), .95, X, IRON)
        if not q:
            m.turn((-6, 0, 79.64), [(0, 2.92), (.6, 2.92), (1.1, 2.2), (1.3, 1.35)],
                   EDGE, 12, axes=(Z, Y, -X))
    m.box((-6.5, 0, 103), (13, 9, 10), OAK, .89)

    m.section("picture rail")
    m.beam((-16, -68, 141), (-16, 68, 141), 8, 2, X, OAK, .48)
    if q < 2:
        # Recessed fascia gives the fastenings somewhere to land.
        m.beam((-14, -68, 109.5), (-14, 68, 109.5), 7, 3, X, OAK, .6)
        for y in (-63, 63):
            m.box((-13.7, y, 125.5), (2, 3, 29), OAK, .38)
        if not q:
            m.beam((-15, -68, 112.5), (-15, 68, 112.5), 4.5, 2, X, "ferrule", .45)


def bridge_rail(m):
    """Bent steel guard for one side of the two-flight road stair.

    The sole plates sit on actual treads, not on the sloped player hull.
    The two elbows of the level landing are continuous, leaving one post
    at each junction. Keep the shoe centres five units in from the edge.
    """
    q = m.lod
    n = (10, 7, 5)[q]
    bend = (6, 3, 2)[q]

    def level(y):
        return .625*min(216, max(0, y)) + .625*min(216, max(0, y-308))

    def tube(path, radius, material=IRON):
        m.sweep(path, circle(radius, n), X, material)

    def roll(h):
        # Roll off over eight units either side of each tangent point.
        a = curve([(0, u, level(u)+h) for u in (208, 213, 218, 224)], bend)
        b = curve([(0, u, level(u)+h) for u in (300, 306, 311, 316)], bend)
        return a+b

    m.section("pipe")
    run = [(0, -6, 0), (0, -6, 29)]
    run += curve([(0, -6, 30), (0, -6, 36), (0, 0, 40), (0, 8, 45)], bend)
    run += roll(40)
    run += curve([(0, 516, 305), (0, 524, 310), (0, 534, 316), (0, 534, 303)], bend+1)
    tube(run+[(0, 534, 270)], 1.55, EDGE)
    tube([(0, -6, 17.25), *roll(21), (0, 534, 297.25)], 1.05)

    m.section("standards")
    # y, actual height of that tread at the anchorage. Keep the bases
    # clear of the noses and land the two long feet over the support.
    for y, height in ((-6, 0), (66, 45), (138, 90), (224, 135), (300, 135),
                      (374, 180), (446, 225), (534, 270)):
        if 0 < y < 524:
            m.round((0, y, height), (0, y, level(y)+39.9), 1.23, X, IRON, n=n)
        if q != 2:
            m.box((0, y, height+.58), (7.5, 8, 1.16), EDGE, .63)
            m.turn((0, y, height), [(1.14, 2.71), (2.5, 2.71), (3.3, 1.88),
                                    (6.4, 1.88)], IRON, n=8 if not q else 6)
        if q == 0:
            for dx in (-2.54, 2.54):
                for dy in (-2.65, 2.65):
                    m.turn((dx, y+dy, height), [(1.14, .58), (1.79, .58)], EDGE, 6)
            if 0 < y < 524:
                m.turn((0, y, level(y)), [(18.4, 1.24), (19, 1.78), (23, 1.78),
                                          (23.6, 1.24)], EDGE, 10)
    if q == 2:
        return
    # The two brackets are cut from angle, bolted to the two supports.
    # A folded flange in shadow under the landing meets the stringers.
    m.section("bearing")
    m.box((0, 262, 124.5), (10, 92, 9), IRON, .7)
    m.box((0, 262, 119), (14, 94, 2), EDGE, .65)
    for y in (229, 296):
        m.box((0, y, 116.5), (12, 17, 3), IRON, .9)
        if not q:
            for side in (-1, 1):
                for at in (y-5, y+5):
                    m.round((side*5, at, 124.5), (side*6, at, 124.5), 1.28, Y, EDGE, 6)

def sorting_frame(m):
    """Lev's open letter rack. The street window faces positive Y.

    The six locked boxes above it are the local mail service's older set.
    The open case underneath was fitted between the window bolts. Three
    stacks are still banded together. The other slots take loose letters.
    """
    q = m.lod
    m.section("carcase")
    m.box((0, 1, 15), (71, 2, 30), WOOD)
    for side in (-1, 1):
        # Curved return over each cheek. The deep plinth forms a stop
        # against the back edge of the sorting table.
        u = 36*side
        m.box((u, 8, 15.75), (2.45, 16, 31.5), WOOD, .41)
        if q != 2:
            cheek = [(u, 16, 2), (u, 16, 24)]
            cheek += [(u, 10+6*cos(t), 24+6*sin(t)) for t in arc(6 if not q else 3, .08, pi/2)]
            cheek += [(u, 1, 30)]
            m.sweep(cheek, clip_rect(2.8, 1.52, .28 if not q else 0), X, WOOD)
            m.box((u, 15.7, 2), (3, 3, 4), IRON, .26)
    m.box((0, 8, 31), (76, 16, 2), WOOD, .42)
    m.box((0, 8.6, 1), (75, 17.2, 2), WOOD, .4)
    for z in (11, 20):
        m.box((0, 8.95, z), (70, 14, 1.12), WOOD, .24)
    for x in (-21, -7, 7, 21):
        m.box((x, 8.86, 16), (1.05, 13.6, 28), WOOD, .17)
    if q == 2:
        return

    m.section("packets")
    # (column, tier, height, skew, tied). Leave some pigeonholes empty.
    for col, row, h, angle, tied in (
            (0, 0, 5.1, -2, True), (1, 0, 1.7, 5, False),
            (3, 0, 3.2, 1, True), (4, 0, 6.1, -4, True),
            (0, 1, 1.8, 4, False), (2, 1, 2.8, -6, False),
            (4, 1, 1.5, -5, False), (1, 2, 4.3, 4, False),
            (2, 2, 1.2, 0, False), (3, 2, 2.4, -7, False)):
        floor = (2., 11.56, 20.56)[row]
        origin = Vector((14*(col-2), 11+angle*.23, floor))
        t = radians(angle)
        across, into = Vector((cos(t), sin(t), 0)), Vector((-sin(t), cos(t), 0))

        def wrap(u0, u1, v0, v1, z0, z1, mat):
            a = origin+across*u0+into*v0+Z*((z0+z1)/2)
            b = origin+across*u1+into*v0+Z*((z0+z1)/2)
            m.beam(a+into*((v1-v0)/2), b+into*((v1-v0)/2),
                   v1-v0, z1-z0, into, mat)

        wrap(-5.54, 5.5, -6.4, 5.7, 0, h, "newsprint")
        if q == 1:
            continue
        wrap(-5.2, 5.66, -6.1, 6.1, h, h+.28, "newsprint")
        if tied:
            wrap(-.48, .48, -6.3, 6.24, h+.28, h+.46, WOOD)
            wrap(-.48, .48, 5.67, 6.24, .02, h+.28, WOOD)
        else:
            wrap(-4.8, 5.1, -3.8, 7.6, h+.28, h+.45, "newsprint")
    if q == 0:
        m.section("indexes")
        for x in (-28, -14, 0, 14, 28):
            m.box((x, 16.6, 1.7), (9, 1.5, 2.2), IRON, .29)
            m.box((x, 17.42, 1.68), (6.8, .18, 1.43), "newsprint")

def parcel_light(m):
    """Deep two-leaf sash and cast fan grille of the baggage office.

    The glazing bar is let into the sill at z=0. Both ends return into
    the 22-unit masonry reveal. Match the twelve chords of the brick
    vault above it at *all* lods, including the little half-round bead.
    """
    q = m.lod
    m.section("outer frame")
    for x in (-41.4, 41.4):
        m.box((x, -4.2, 33), (4.45, 8, 66), WOOD, .51)
    for h in (2.2, 65.65):
        m.box((0, -5.5, h), (86, 9.7, 4.4), WOOD, .74)
    # Timber casements. The two halves close against the centre stop.
    m.box((0, -4, 33), (5.4, 7.7, 59), WOOD, .38)
    m.box((0, -5.3, 40.2), (81, 5.5, 3.4), WOOD, .33)
    for x in (-21.5, 21.5):
        m.box((x, -3.4, 33), (2.5, 5.9, 59), WOOD, .38)
    m.section("radial grille")
    def arch(r, y):
        return [(round(43*cos(t))+r*cos(t), y, 66+round(44*sin(t))+r*sin(t))
                for t in arc(12, 0, pi)]
    m.sweep(arch(-1.4, -4.5), clip_rect(8, 4.6, .6 if not q else 0), Y, IRON)
    m.sweep(arch(.12, -21), clip_rect(3.6, 3.8, .58 if not q else 0), Y, IRON)
    for x in (-42.55, 42.55):
        m.box((x, -20.97, 32.9), (3.25, 3.58, 66.6), IRON, .64)
    # The archivolt slopes back to the crown of the fanlight.
    m.sweep([(11*cos(t), -7, 67+11*sin(t))
             for t in arc((16, 10, 6)[q], 0, pi)], clip_rect(5, 2.9), Y)
    for t in list(arc(6, 0, pi))[1:-1]:
        m.beam((11*cos(t), -7, 67+11*sin(t)), (41*cos(t), -6, 66+42*sin(t)),
               4, 2.4, Y, edge=.45)
    if q == 2:
        return
    m.section("latch and guards")
    # Exterior cage still has the lock and stops from the parcel cages.
    for z in (7, 57):
        m.box((0, -17, z), (86, 2.7, 2.65), IRON, .52)
    for x in (-32, -11, 11, 32):
        m.round((x, -19, .14), (x, -19, 66), .97, X, IRON, 9)
        if not q:
            for z in (7, 57):
                m.turn((x, -19, z-2.2), [(0, 1.25), (.83, 1.95),
                                           (3.57, 1.95), (4.4, 1.24)], EDGE, 8)
    m.box((0, -18, 66), (86, 5.6, 4.5), IRON, .45)
    m.turn((0, -20.65, 66), [(0, 4.35), (1.3, 4.35), (2.2, 3.75), (2.9, 2.2)],
           EDGE, (16, 8)[q], axes=(X, Z, -Y))
    if q:
        return
    m.section("drip and ears")
    # Pressed drip mould, following the outer radius of the jointed stone.
    path = [(round(53*cos(t)), -31.2, 66+round(54*sin(t))) for t in arc(12, 0, pi)]
    m.sweep(path, clip_rect(2.8, 3.3, .48), Y, STONE)
    for side in (-1, 1):
        x = side*48
        m.turn((x, -32.8, 0), [(0, 4.2), (2, 4.2), (5, 3.1),
                              (6, 2.6), (54, 2.6), (57, 3.9), (59, 3.9)], STONE, 12)
        for z in (9, 54):
            m.box((side*36, -8.2, z), (9, 1.5, 3.15), IRON, .27)
            m.round((side*40, -9.45, z-2.03), (side*40, -9.45, z+2.03), 1.15, X, EDGE)
    m.box((0, -9.44, 21), (5.22, 2.2, 9), IRON, .67)
    m.round((0, -10, 23), (0, -13.8, 23), 1.4, X, EDGE, 8)
    m.round((0, -13.55, 23), (7.43, -13.55, 22.5), .86, Z, EDGE, 8)

def viaduct_bow(m):
    """Paired flanges on the shallow arch carrying the old tram approach.

    The 12 chord points agree with the load bearing masonry in underpass.
    A full-width angle seats the concrete repair on the original ironwork.
    The entrance is unobstructed between x=-82 and +82.
    """
    q = m.lod
    m.section("spring seats")
    for side in (-1, 1):
        x = side*94
        m.box((x, -5.5, 15), (22, 12.5, 30), PLINTH, 1.8)
        m.box((x, -5.7, 32), (23, 13, 4), STONE, .78)
        m.box((x, -4.15, 81), (17, 8.8, 94), TIN, .9)
        m.box((x, -6, 129), (24, 12.5, 7), IRON, 1)
        if q < 2:
            for j in (-6, 6):
                m.box((x+j, -8.8, 80), (2.55, 3, 93), IRON, .35)
            m.box((x, -6.23, 36.5), (20, 12.9, 6), IRON, .87)
            m.turn((x, -6.5, 119), [(0, 5), (2, 6), (3, 6), (7, 7.8)], TIN, 10)
        if not q:
            for z in (46, 75, 104):
                for j in (-5.9, 5.9):
                    m.round((x+j, -10, z), (x+j, -11.5, z), 1.21, Z, EDGE, 7)

    m.section("arch web")
    def bow(extra, y):
        return [(round(82*cos(t))+extra*cos(t), y, 130+round(48*sin(t))+extra*sin(t))
                for t in arc(12, 0, pi)]
    m.sweep(bow(7, -3.84), clip_rect(8.1, 14), Y, TIN)
    for d in (.8, 13):
        m.sweep(bow(d, -5.5), clip_rect(11.75, 3.45, .45 if q == 0 else 0), Y, IRON)
    m.box((0, -5.2, 198), (222, 11.1, 10), TIN, 1)
    m.box((0, -7.18, 204), (225, 14.7, 5), IRON, .72)
    if q == 2:
        return
    m.section("radial straps")
    for a, b in zip(bow(.2, -9.2)[1:-1], bow(13, -9.2)[1:-1]):
        m.beam(a, b, 3.7, 4.5, Y, IRON, .46)
    for side in (-1, 1):
        for i in (0, 1):
            x = side*(58+i*27)
            m.beam((x, -4.44, 175-i*18), (x, -4.44, 194),
                   9.7, 4, Y, IRON, .58)
    if not q:
        m.section("rivet rows")
        for a, b in zip(bow(7, -7.7), bow(7, -7.7)[1:]):
            for d in (.28, .72):
                x, y, z = Vector(a).lerp(Vector(b), d)
                m.round((x, y+.8, z), (x, y-1.75, z), 1.2, Z, EDGE, 7)
        for x in range(-100, 101, 20):
            m.round((x, -10.5, 198), (x, -12.1, 198), 1.36, Z, EDGE, 7)
        # Two rolled braces are held between the flat and the bow.
        for side in (-1, 1):
            m.hoop((side*72, -4.3, 182.55), 10.9, 2.4, Y, EDGE, 16, depth=6.2)
    m.box((0, -6.8, 190), (19, 13.8, 24), TIN, 1.9)
    m.turn((0, -13, 190), [(0, 6.6), (1.9, 6.6), (3.4, 5.4), (3.9, 3.6)],
           IRON, (16, 8)[q], axes=(X, Z, -Y))


def bridge_vent(m):
    """Narrow barred upper light and ventilated roundel near the pavement."""
    q = m.lod
    m.section("inspection shutters")
    # A lattice of downward-sloping louvres stands off the dark recess.
    m.box((0, -1.15, 130), (44, 2.7, 78), IRON)
    for x in (-25, 25):
        m.box((x, -3.35, 131), (7.1, 7.3, 93), STONE, .63)
    for h in (86, 172):
        m.box((0, -4.5, h), (61, 9.7, 8.5), PLINTH, .85)
    for x in (-19.5, 0, 19.5):
        m.box((x, -10.3, 129.25), (3.45, 4.5, 78), TIN, .37)
    if q < 2:
        for h in range(95, 168, 9):
            m.sweep([(-22, -5.54, h), (22, -5.54, h)],
                    [(-2.53, -3.5), (2.98, 1.52), (2.98, 4.5), (-2.53, -.53)], Y, TIN)
        for h in (114, 143):
            m.box((0, -10, h), (45.7, 3.92, 3.6), IRON, .57)
    m.section("air inlet")
    n = (24, 14, 10)[q]
    p = (0, 0, 40)
    m.turn(p, [(-.65, 18), (1.75, 18)], IRON, n, axes=(X, Z, -Y))
    m.hoop((0, -3.52, 40), 18.9, 5.4, Y, PLINTH, n, depth=7.45)
    m.hoop((0, -7.85, 40), 16.6, 2.85, Y, TIN, n, depth=3.62)
    for x in ((-9, -3, 3, 9) if q != 2 else (-6, 6)):
        h = sqrt(16.2**2-x**2)
        m.round((x, -5, 40-h), (x, -5, 40+h), 1.27, X, EDGE, 8)
    if q:
        return
    for t in list(arc(8, pi/8, 2*pi+pi/8))[:-1]:
        x, z = 19.25*cos(t), 40+19.25*sin(t)
        m.round((x, -6.5, z), (x, -8.75, z), 1.19, Z, IRON, 7)

    m.section("hangers")
    for x in (-18, 18):
        m.box((x, -3.89, 189.5), (6.32, 7.98, 26), TIN, .7)
        support = curve([(x, -7, 178), (x, -8.4, 192),
                         (x, -12.2, 196), (x, -21, 198.6)], 6)
        m.sweep(support, clip_rect(5.15, 4.2, .57), X, IRON)
    m.box((0, -10.5, 202), (71, 21.53, 6.22), TIN, .62)


def winding_gear(m):
    """Inboard side of the lift. Axle, paired take-up drums and a chain
    reduction. The sheet and both stops travel on the other side of the
    wall. The old release feeds into the box on the left bearing.
    """
    q = m.lod
    n = (24, 12, 8)[q]
    axis = Y, Z, X
    m.section("cheek brackets")
    for sign in (-1, 1):
        x = 47*sign
        m.box((x, -1.8, 139), (12, 4.4, 47), IRON, .75)
        m.box((x, -13, 121), (9, 28, 5), EDGE, .52)
        m.beam((x, -6, 157), (x, -24, 125), 5.5, 4.5, X, EDGE, .72)
        m.turn((x, -17, 136), [(-4, 14.5), (2.85, 14.5), (4.25, 13)], TIN, n, axes=axis)
        if q == 0:
            for z in (119, 158):
                for side in (-3, 3):
                    m.round((x+side, -3.5, z), (x+side, -5.35, z), 1.11, X, TIN, 6)
    m.section("split shaft and drums")
    m.turn((0, -17, 136), [(-65, 4.65), (58, 4.65)], IRON, n, axes=axis)
    for x in (-26, 26):
        centre = x, -17, 136
        m.turn(centre, [(-14.5, 11), (-13, 12.5), (13, 12.5), (14.5, 11)], ZINC, n,
               axes=axis)
        for u in (-15, 15):
            m.turn(centre, [(u-1, 15.27), (u+1, 15.27)], IRON, n, axes=axis)
        if not q:
            # Each winding is a continuous helix, with the free end led
            # back into the lintel rather than cut in mid air.
            def coil(t):
                return (x-11.55+t*3.3/(2*pi), -17+12.71*sin(t), 136+12.71*cos(t))
            cable = [coil(t) for t in arc(126, 0, 14*pi)]
            m.sweep(cable+[(x+11.55, .76, 148.71)], circle(1.09, 6), X, EDGE)
    m.section("ratchet and release")
    m.turn((-57, -17, 136), [(-3, 12), (1.5, 12), (3, 11)], EDGE, n, axes=axis)
    m.hoop((-61, -17, 136), 12.3, 3, X, TIN, n, depth=3)
    if not q:
        for t in list(arc(14))[:-1]:
            u, v = cos(t), sin(t)
            m.beam((-57, -17+11.4*u, 136+11.4*v),
                   (-57, -17+14.66*u, 136+14.66*v), 4.0, 2.63, X, IRON, .29)
    m.box((-75, -4.7, 105), (14.6, 10.3, 19), EDGE, 1.56)
    m.round((-75, -5, 70), (-75, -5, 97), 1.37, X, ZINC, 10)
    if q != 2:
        for z in (81, 92):
            m.box((-75, -3.63, z), (6.5, 7.63, 2.5), IRON, .4)
        for side in (-1, 1):
            m.round((-75+side*4.55, -8, 110), (-75+side*4.55, -11, 110),
                    1.21, Z, TIN, 6)
    run = curve([(-75, -6, 113), (-75, -6, 130),
                 (-73, -17, 136), (-64.5, -17, 136)], (10, 7, 4)[q])
    m.sweep(run, circle(2.2, (10, 8, 6)[q]), Y, IRON)


def dressing_case(m):
    """Old enamel dispensary. The player opens a hinged field tray.
    Fixed parts stay on the wall, including the last two gauze rolls.
    """
    q = m.lod
    m.section("formed shell")
    m.box((0, -.85, 0), (39, 2, 39), TIN, .87)
    for u in (-18.73, 18.73):
        m.box((u, -6.28, 0), (2.2, 10.6, 40.5), EDGE, .69)
    for h in (-19.13, 19.13):
        m.box((0, -6.02, h), (36.58, 11.2, 2.63), EDGE, .72)
    m.box((0, -6.3, -1.5), (36, 9.8, 1.41), TIN, .35)
    m.box((0, -10.82, -.16), (35.8, 1.01, 2.23), IRON, .22)
    m.section("hinges and gauze")
    for u in (-12, 12):
        m.round((u-3.51, -12.43, -17.24), (u+3.51, -12.43, -17.24),
                1.42, Z, IRON, (10, 7, 6)[q])
        m.box((u, -11.66, -19.21), (5.8, 1.45, 3.18), TIN, .39)
    if q == 2:
        return
    for u, width in ((-11.8, 8.91), (-1.7, 9.1)):
        # Core and material are distinct at arm's length.
        m.hoop((u, -6.16, 3.06), 2.43, 2.81, Y, "dressing", (18, 10)[q], depth=7.42)
        m.hoop((u, -6.16, 3.06), 1.34, .61, Y, WOOD, (14, 8)[q], depth=7.56)
        if q == 0:
            m.box((u, -5.97, -12.98), (width, 7.72, 9.5), "dressing", .77)
    if not q:
        for u in (-14.75, 14.75):
            for z in (-14.62, 14.62):
                m.round((u, -1.58, z), (u, -2.7, z), 1.16, X, IRON, 7)


def field_tray(m):
    """Hinge centre at ground zero. Hinge pin is on the fixed casing.
    The return lips become stops for ampoules when the tray folds down.
    """
    q = m.lod
    m.section("folding tray")
    m.box((0, .91, 17), (34.48, 1.81, 34.26), "dressing", .56)
    m.box((0, -.04, 16.64), (5.88, .46, 19.81), EDGE, .19)
    for x in (-6.35, 6.35):
        m.box((x, -.03, 16.64), (6.97, .44, 5.6), EDGE, .18)
    if q == 2:
        return
    m.section("returns")
    for x in (-16.3, 16.3):
        m.box((x, 2.49, 17.21), (1.49, 1.64, 32.4), TIN, .4)
    m.box((0, 2.58, 32.9), (31.5, 1.82, 1.1), TIN, .37)
    m.box((0, 2.02, 22.2), (23.7, .65, 10.8), TIN, .12)
    m.box((0, 2.38, 22.2), (22.43, .21, 9.86), "newsprint")
    m.section("finger pull")
    path = [(-5, .47, 30.2), (-5, -1.94, 30.2), (-4.27, -2.97, 30.2),
            (4.27, -2.97, 30.2), (5, -1.94, 30.2), (5, .47, 30.2)]
    m.sweep(path, circle(.95, 8 if not q else 5), Z, IRON)
    if not q:
        for x in (-13.65, 13.65):
            for z in (3.7, 30.8):
                m.round((x, .1, z), (x, -.49, z), .8, X, TIN, 7)


def bill_column(m, *, street=False):
    """The tram company's old posting column, now requisitioned.

    The three full sheets meet at the uprights. Share the actual wall
    vertices between them so that the paper never fights a second opaque
    layer at grazing angles. Each sheet is mapped in arc length.
    """
    q = m.lod
    foot = (0, 0, 0)
    if q == 3:
        m.turn(foot, [(0, 32), (143, 32)], PLINTH, 12)
        return
    steps = (16, 9, 5)[q]
    n = 3*steps
    first = -5*pi/6
    m.section("drum on a stone foot")
    if q < 2:
        m.turn(foot, [(-1, 35), (4.1, 35), (6.5, 32), (13.4, 32), (14.1, 30)],
               PLINTH, n, first)
        m.turn(foot, [(13, 32), (15, 33), (18, 33), (19.5, 29.7), (21, 29.7)],
               EDGE, n, first)
    else:
        m.turn(foot, [(-1, 34), (20.5, 31)], PLINTH, n, first)
    m.section("municipal sheets")
    start = len(m.charts)
    m.turn(foot, [(20, 29), (134, 29)], IRON, n, first)
    import cab_post
    stock = cab_post.BILL if street else ("union", "herald", "bird")
    for sheet, mat in enumerate(stock):
        for j in range(steps):
            l = .003+.994*j/steps
            r = .003+.994*(j+1)/steps
            m.charts[start+sheet*steps+j] = (mat, [(l, .998), (r, .998),
                                                   (r, .002), (l, .002)])
    if street:
        cab_post.skin(m,steps,first)
    m.section("crown and cornice")
    if q == 2:
        m.turn(foot, [(133, 31), (144, 35), (154, 7)], ZINC, n, first)
        return
    m.turn(foot, [(133, 30), (135, 33), (138, 33), (139.4, 31), (142.5, 31),
                  (145.5, 36.4), (147.7, 36.4)], IRON, n, first)
    m.turn(foot, [(147.6, 36), (149.4, 32), (156.5, 8), (157, 4)], ZINC, n, first)
    m.turn(foot, [(155, 7), (158, 7), (159, 4.5), (164, 4.5),
                  (165, 6), (169, 6), (171, 3)], TIN, (18, 9)[q])
    for angle in list(arc(3, first, first+2*pi))[:-1]:
        x, y = 29*cos(angle), 29*sin(angle)
        m.round((x, y, 19), (x, y, 135), 1.59, X, EDGE, 9)
        for z in (20, 129):
            m.turn((x, y, z), [(0, 2.68), (4, 2.68), (6, 1.74)], TIN, (10, 6)[q])
    if q == 0:
        m.section("pressed seams and studs")
        for t in list(arc(12, first, first+2*pi))[:-1]:
            u, v = cos(t), sin(t)
            m.round((5*u, 5*v, 156.7), (35.6*u, 35.6*v, 148.44), .85, Z, TIN, 6)
            m.round((30.6*u, 30.6*v, 141.1), (32*u, 32*v, 141.1), 1.38, Z, TIN, 7)

def register_arm(m):
    """A public unit clamped to two window piers, facing the tramway.

    Origin at the centre of the old ministry door sill. The detachable
    monitor bay and the lower reader are stock models, independently lit.
    All this steel is above the pedestrian envelope except for the ribs
    beside the reader. Their solid backing and sill are Hammer solids.
    """
    q = m.lod
    plate = "armour"
    m.section("broken vertical")
    def blade(x, stations):
        rings = []
        for height, depth, w, t in stations:
            rings.append([Vector((x+a, depth+b, height))
                          for a, b in clip_rect(w, t, min(t, w)*.17 if q < 2 else 0)])
        m.skin(rings, plate)
    # The larger shoe carries the cable from the tram stop. Keep the
    # other one clear of the flue on the office return.
    for side in (-1, 1):
        height = 456 if side > 0 else 397
        x = side*96
        blade(x, [(117, 23, 9, 22), (155, 35, 24, 46), (216, 36, 24, 44),
                  (329, 29, 28, 34), (height-25, 36, 25, 48),
                  (height, 26, 20, 27)])
        # An offset web against the wall. Its folded flange meets the
        # plaster between floors and leaves the low cornice intact.
        for h in (203, 317, height-36):
            m.box((x, 10, h), (36, 15, 17), TIN, 2)
        m.beam((x, 36, 171), (side*63, 87, 234), 13, 23, X, plate, 2.25)
        m.beam((x, 31, 332), (side*56, 83, 304), 14, 18, X, EDGE, 1.7)
        if q < 2:
            m.beam((x+side*10, 35, 165), (x+side*10, 31, 334), 7, 13, X, EDGE, 1)
            m.box((x, 43, height-31), (12, 27, 23), EDGE, 2)
            m.round((x, 47, height-32), (x, 65, height-32), 9, Z, plate, 8)
            # Insulators and saddle for the feed from the old switch room.
            for h in ((height-35, height-27) if q == 0 else (height-32,)):
                m.round((x, 63, h), (x, 71, h), 3.7, Z, EDGE, 8)
    m.section("cradle")
    m.box((0, 47, 276), (211, 31, 45), plate, 4)
    for h in (230, 307):
        m.box((0, 66, h), (164, 28, 17), EDGE, 2)
    # Both cheeks turn outwards to frame the recessed registration unit.
    m.section("queue side")
    for side in (-1, 1):
        blade(side*58, [(5, 19, 9, 14), (32, 19, 15, 15), (92, 21, 15, 18),
                        (107, 25, 11, 21)])
        if q < 2:
            m.beam((side*57, 14, 82), (side*55, 46, 109), 7, 7, X, EDGE, .8)
            m.box((side*58, 28.5, 51.2), (6, 3, 33), TIN, .72)
    m.beam((-66, 25, 108), (66, 25, 108), 43, 5, Y, plate, 1.43)
    if q == 2:
        return
    m.section("harness")
    # Two flexible returns disappear above the lower window. Sweep the
    # curves as one hose each. They hang clear of the old stone hood.
    for s in (-1, 1):
        start = (s*46, 24, 107)
        lead = [(s*41, 65, 126), (s*104, 68, 112), (s*99, 52, 166)]
        m.sweep(curve([start, *lead], 14 if not q else 7),
                circle(2.82, 8 if not q else 5), Y, EDGE)
    if q == 0:
        m.section("front louvres")
        for h in range(82, 100, 3):
            for s in (-1, 1):
                m.box((s*58, 30.5, h), (13, 4, 1.1), EDGE)
        for s in (-1, 1):
            for h in (16, 26, 74):
                m.round((s*58, 24, h), (s*58, 28.2, h), 1.4, Z, TIN, 7)
        m.box((0, 38, 104.6), (89, 6, 2.7), TIN, .84)

def remittance(m):
    """The original pay counter has been closed since the post took over."""
    exchange_window(m, notices=False)


def register_case(m):
    """Shift sheets now occupy the second window of the same office."""
    exchange_window(m, notices=True)


def validator(m):
    """Armoured transfer desk, between the main gatepost and the fixed grille.

    Local +Y is the platform. The slopes leave the rear of the standard
    terminal clear. The hood carries a bank of three recessed optical heads
    and its return supports the light over the officer's document table.
    """
    q = m.lod
    steel = "armour"

    def shell(stations, mat):
        # The head and plinth are folded plate, with the seam on the back.
        rings = []
        for z, width, front, back, chamfer in stations:
            rings.append([Vector((x, y+(front+back)*.5, z))
                          for x, y in clip_rect(width, front-back, chamfer)])
        m.skin(rings, mat)

    if q == 3:
        shell([(0, 86, 36, -37, 6), (127, 86, 36, -37, 6)], steel)
        return

    m.section("anchored skirt")
    shell([(0, 87, 38, -37, 6), (9, 87, 38, -37, 6),
           (18, 82, 33, -36, 6)], TIN)
    shell([(17, 80, 32, -35, 6), (46, 80, 32, -35, 6),
           (64, 84, 35, -37, 8), (105, 84, 35, -37, 8),
           (118, 81, 32, -36, 5)], steel)
    m.section("visor")
    shell([(102, 85, 37, -35, 7), (109, 88, 56, -37, 10),
           (117, 88, 56, -37, 10), (129, 82, 35, -35, 7)], TIN)
    shell([(108, 87, 54, -36, 9), (109, 89, 57, -37, 9),
           (112, 89, 57, -37, 9), (113, 87, 54, -36, 9)], steel)
    # One pressed flange with two folded cheeks, tilted towards the
    # arriving passenger. Leave 9 units over the tall stock display.
    def folded(p, a, b, mat):
        m.skin([[Vector((x, y, z)) for x, z in p] for y in (a, b)], mat)

    folded([(-33, 97), (33, 97), (33, 88), (23, 72), (-23, 72), (-33, 88)], 34, 37, TIN)
    folded([(-27, 93), (27, 93), (27, 89), (19, 77), (-19, 77), (-27, 89)], 36, 38, steel)
    for s in (-1, 1):
        path = [(s*41, -25, 13), (s*41, -11, 48),
                (s*43, 11, 80), (s*43, 29, 106)]
        m.sweep(path, clip_rect(5, 14, 1.3), X, TIN)
    if q == 2:
        return

    m.section("optical carriage")
    for x, r in ((-13, 3.4), (0, 6.6), (13, 3.4)):
        m.turn((x, 38, 85), [(-.8, r+1.4), (1.3, r+1.4), (2.7, r+.35)],
               TIN, (16, 8)[q], axes=(X, -Z, Y))
        m.round((x, 40.6, 85), (x, 41.1, 85), r*.88, Z, EDGE, 12)
        if q == 0:
            m.round((x, 41, 85), (x, 41.3, 85), r*.59, Z, steel, 12)
    # Side access for maintenance. The vent louvers are rolled over the
    # edge of the pressing on the staff side, under the exhaust elbow.
    m.section("exhaust")
    m.box((-41.7, -15, 85), (2.4, 24, 28), TIN, 1)
    m.box((-43, -15, 85), (1, 20, 23), steel)
    if q == 0:
        for j in range(5):
            m.beam((-44.2, -24, 77+4*j), (-44.2, -6, 77+4*j),
                   3.3, 1.3, (X+Z*.48).normalized(), EDGE, .4)
    for s in (-1, 1):
        m.beam((s*29, 38, 100), (s*29, 51, 107), 4, 4, X, EDGE, .55)
        if q == 0:
            for z in (76, 91):
                m.round((s*38.5, 26, z), (s*43.5, 26, z), 1.4, Z, TIN, 8)
    # The service conduit goes under the raised metal lip of the reader.
    m.section("power lead")
    m.sweep([(10, 32, 68), (10, 41, 66), (13, 46, 62),
             (19, 47, 55), (21, 46, 42), (21, 45, 38)], circle(1.12, 7), X, EDGE)
    m.round((10, 33, 68), (10, 37, 68), 3.75, Z, TIN, 12)


def requisition(m):
    """A weighted allocation banner fixed to the iron gallery.

    The new clamp jaws straddle the old fascia at y=-20. The sheet
    faces +Y and has one continuous, unmirrored print on the public side.
    """
    q = m.lod
    m.section("balcony clamps")
    for x in (-49, 49):
        m.beam((x, -15.5, 26), (x, -15.5, 202), 5, 5, Y, IRON, .9)
        m.beam((x, -19, 197), (x, 3, 197), 6, 6, X, TIN, .7)
        m.beam((x, -16, 162), (x, -.8, 196), 3.8, 3.8, X, IRON, .6)
        m.box((x, -17.95, 43), (13.5, 5.5, 24), EDGE, .7)
        if q < 2:
            for z in (33.5, 51.5):
                m.box((x, -13.1, z), (14, 4.7, 3.5), TIN)
                if q == 0:
                    for u in (-4.55, 4.55):
                        m.round((x+u, -11.2, z), (x+u, -9.6, z), 1.21, Z, EDGE, 6)
            m.box((x, -.08, 195), (5.1, 8.1, 10.4), EDGE, 1.1)

    m.section("roller and hem")
    for z, r in ((193, 2.64), (.5, 1.6)):
        m.round((-53, 0, z), (53, 0, z), r, Y, TIN, 10)
        if q < 2:
            for s in (-1, 1):
                m.round((s*52, 0, z), (s*54, 0, z), r+1.1, Y, EDGE, 10)

    # The free length bows between the two rollers. Make the back the
    # return of the very same section so there are no coplanar sheets.
    m.section("transfer authority")
    nx, nz = ((24, 14), (14, 8), (8, 4))[q]
    rings = []
    for j in range(nz+1):
        h = j/nz
        def point(i, side):
            u = i/nx
            wrinkle = sin(2*pi*(2.8*u+.21*h)) + .43*sin(2*pi*(5.2*u-.36*h))
            y = sin(pi*h)*(2.45 + 1.46*wrinkle) + side*.35
            return Vector((45.8-91.6*u, y, 1+191*h))
        rings.append([point(i, 1) for i in range(nx+1)] +
                     [point(i, -1) for i in range(nx, -1, -1)])
    m.skin(rings, TIN)
    for j in range(nz):
        for i in range(nx):
            k = j*2*(nx+1)+i
            a, b = .004+.992*i/nx, .004+.992*(i+1)/nx
            c, d = .998-.996*j/nz, .998-.996*(j+1)/nz
            m.charts[k] = ("transfer", [(a,c), (b,c), (b,d), (a,d)])


def coach_rail(m):
    """One side of the commuter coach, drawn about x=-24 on its floor.

    The seats stop 29 units from centre. Keep the bases inside that line
    and the aisle clear for a 32-unit hull. Only the four floor uprights
    meet a standing player. Separate convexes keep the gaps passable.
    """
    q = m.lod
    posts = (-190, -63, 63, 190)
    if q == 3:
        for y in posts:
            m.box((-1, y, 45), (2.2, 2.2, 90))
        return

    n = (10, 7, 5)[q]
    m.section("returned_tube")
    # The ends turn up into the roof at both vestibules. Keep the main
    # straight in one UV run, including the two tangent bends.
    path = [(1.5, -281, 134.25), (1.5, -281, 115)]
    bend = [(1.5, -274-7*cos(a), 108-7*sin(a))
            for a in arc((5, 3, 1)[q], 0, pi/2)]
    path.extend(bend)
    path.extend([(x, -y, z) for x, y, z in reversed(path)])
    m.sweep(path, circle(.91, n), X, EDGE)

    m.section("stanchions")
    for y in posts:
        # Kick inwards above the sitting passengers' shoulders.
        stem = [(-1, y, -.12), (-1, y, 83), (-.81, y, 84.5),
                (1.32, y, 90.3), (1.5, y, 91.5), (1.5, y, 100.92)]
        m.sweep(stem, circle(.97, n), Y, EDGE)
        if q < 2:
            m.turn((-1, y, 0), ((-.25, 2.45), (.45, 2.45), (.87, 1.62),
                                 (2.3, 1.35), (2.5, 1.15)), IRON, n)
            m.turn((1.5, y, 0), ((97.4, 1.09), (98.1, 1.43), (100.91, 1.43)), IRON, n)
            m.round((1.5, y-2.25, 101), (1.5, y+2.25, 101), 1.49, X, IRON, 10)
        if q == 0:
            for s in (-1, 1):
                m.round((-1, y+s*1.91, .38), (-1, y+s*1.91, .78), .28, X, TIN, 6)
            m.round((-1, y, 42), (-1, y, 69), 1.08, Y, TIN, 12)

    m.section("ceiling_saddles")
    for y in (-125, 125):
        m.round((1.5, y, 101.1), (1.5, y, 134.25), .76, X, EDGE, 8)
        if q < 2:
            m.round((1.5, y-1.75, 101), (1.5, y+1.75, 101), 1.36, X, IRON)
    if q < 2:
        for y in (-281, -125, 125, 281):
            m.turn((1.5, y, 0), ((130.6, 1.15), (132.5, 1.46),
                                 (133.3, 2.64), (134.25, 2.64)), EDGE, n)

    m.section("suspended_handholds")
    # Standee pockets beside the seat ends. One anchor has lost its
    # wooden handle. The two sides are installed facing one another.
    for y in (-243, -151, -26, 25, 148, 236):
        if q < 2:
            m.round((1.5, y-1.2, 101), (1.5, y+1.2, 101), 1.38, X, IRON)
        if y == -151:
            continue
        m.beam((1.5, y, 100.5), (1.5, y, 87.8), .42, 1.58, X, IRON)
        if q == 0:
            m.box((1.5, y, 89.1), (.82, 1.95, 2.35), TIN, .18)
            m.round((.95, y, 89.3), (2.05, y, 89.3), .34, Y, IRON, 6)
        grip = [(-3.52, 80), (-4.12, 80.54), (-4.13, 81.46),
                (-1.12, 87.67), (0, 88.1), (1.12, 87.67),
                (4.13, 81.46), (4.12, 80.54), (3.52, 80)]
        if q:
            grip = [(-4, 80), (-4, 81.4), (-.83, 88), (.83, 88), (4, 81.4), (4, 80)]
        m.sweep([(1.5, y+d, z) for d, z in grip],
                circle(.55, (7, 5, 4)[q]), X, EDGE, closed=True)
        if q < 2:
            m.round((1.5, y-3.4, 80), (1.5, y+3.4, 80), .77, X, WOOD)


def coach_socket(m):
    """Fluted metal pendant above the 18-unit stock dome. Origin at the rim."""
    q = m.lod
    n = (16, 10, 6)[q]
    m.section("ceiling_rose")
    if q == 2:
        profile = ((-.23, 9.35), (3.35, 2), (23, 2), (24.3, 4.7))
    else:
        profile = ((-.23, 9.35), (1.31, 9.35), (1.56, 8.93), (3.18, 4.4),
                   (3.42, 2.06), (4.3, 2.06), (4.65, 1.48), (20.3, 1.48),
                   (20.81, 2.3), (22.45, 4.73), (24.3, 4.73))
    m.turn((0, 0, 0), profile, EDGE, n)
    if not q:
        for z in (5.32, 19.85):
            m.turn((0, 0, z), ((-.38, 1.51), (-.2, 1.87), (.2, 1.87),
                               (.38, 1.51)), TIN, 12)
        for x, y in circle(9.22, 4, pi/4):
            m.round((x, y, .52), (1.04*x, 1.04*y, .52), .36, Z, IRON, 6)


def shed_standard(m):
    """Riveted iron shoe under the stock 568-HU train-shed truss.

    Every bearing has a 38 by 40 footing. The truss and its T section
    start at 114. Keep a flat bed there, with room for a return angle
    and the four nuts clear of the post. No seam below a brush overhang.
    """
    q = m.lod

    def course(points, mat):
        rings = [[Vector((x, y, z)) for x, y in clip_rect(2*w, 2*h, cut)]
                 for z, w, h, cut in points]
        m.skin(rings, mat)

    if q == 3:
        # One convex hull allows navigation to graze either shoulder.
        # A flange, rivet or nut must never catch a passenger.
        course([(0, 18.7, 19.7, 4), (16, 18.7, 19.7, 4),
                (114, 15, 15, 4)], PLINTH)
        return

    m.section("wheel curb")
    if q == 0:
        base = [(0, 19, 20, 4), (4, 19, 20, 4), (5.7, 17.5, 18.5, 3.6),
                (15.3, 17.5, 18.5, 3.6), (17, 16, 17, 3.5)]
    else:
        base = [(0, 19, 20, 4), (15.5, 17.75, 18.75, 4), (17, 16, 17, 3.5)]
    course(base, PLINTH)
    m.section("stone pedestal")
    stem = [(17, 16, 17, 3.5), (38.3, 15.32, 16.32, 3.5)]
    if not q:
        stem[1:1] = [(18.2, 17, 18, 3.6), (20.8, 17, 18, 3.6),
                     (22.4, 15.4, 16.4, 3.5), (36.2, 15.4, 16.4, 3.5)]
    stem += [(40.8, 17.26, 17.26, 3.5), (43, 17.26, 17.26, 3.5),
             (44.25, 16, 16, 3.5)]
    course(stem if q != 2 else [(17, 16, 17, 4), (44.25, 16, 16, 4)], STONE)
    m.section("octagonal casting")
    course([(44.25, 15.6, 15.6, 2.27), (47.1, 15.6, 15.6, 2.27)], IRON)
    barrel = [(47.1, 14.68), (51, 14.68), (55, 12.64),
              (94.38, 11.61), (98.25, 12.75), (102.75, 12.75),
              (108, 15.51)]
    if not q:
        barrel[3:3] = [(55.5, 12.95), (56.8, 12.95), (57.5, 12.58), (78, 12.04)]
        barrel[-3:-3] = [(94.88, 12.27), (96.03, 12.27)]
    if q == 2:
        barrel = [(47.1, 14.68), (55, 12.64), (96, 11.72), (108, 15.51)]
    m.turn((0, 0, 0), barrel, IRON, 8, pi/8)
    m.section("truss seat")
    cap = [(108, 15, 15, 3), (110.5, 16.72, 16.72, 3.1), (114, 16.72, 16.72, 3.1)]
    course(cap, IRON)
    if q == 0:
        m.section("stiffeners")
        for a in (0, pi/2, pi, 3*pi/2):
            c, s = cos(a), sin(a)
            m.beam((c*11.6, s*11.6, 57.25), (c*10.7, s*10.7, 94.53),
                   2.18, 2.85, Vector((c, s, 0)), IRON, .5)
        m.section("holding down bolts")
        for x in (-13.0, 13.0):
            for y in (-12.2, 12.2):
                m.turn((x, y, 47.1), [(0, 1.65), (1.22, 1.65), (1.39, 1.44),
                                       (1.4, .91), (2.38, .91)], IRON, 6)
                m.turn((x, y, 114), [(0, 1.51), (1.5, 1.51), (1.73, 1.26)], IRON, 6)


def platform_sash(m):
    """Exposed frame of the paired 180 x 129 HU platform lights.

    The stock panel supplies the backing and glass. Its alpha mask gives
    the position of each pane in a 512 square. Work from the face inwards
    so one template can face either platform without swapping the bays.
    """
    q = m.lod
    # Local +Y points towards the passenger. The original sill is level
    # with z=0. Each spring is at row 182, each transom at row 255.
    def along(u):
        return (256-u)*180/512

    def above(v):
        return (512-v)*129/512

    spring = above(182)
    m.section("paired lights")
    for u in (135.5, 376.5):
        mid = along(u)
        run, rise = 93*180/512, 93*129/512
        samples = (18, 11, 7)[q]
        path = [(mid+run*cos(a), .62, spring+rise*sin(a))
                for a in arc(samples, 0, pi)]
        # Roll the iron bead continuously around the springing. Between
        # the lips keep all of the glazing, especially the thin end panes.
        m.sweep([(mid+run, .62, -.09), *path, (mid-run, .62, -.09)],
                clip_rect(2.26, 2.45, .34 if not q else 0), Y, IRON)
        m.beam((mid-run, 1, above(255)), (mid+run, 1, above(255)),
               2.53, 2.52, Y, IRON, .24)
        if q < 2:
            for offset in (-37.7, 37.7):
                x = along(u+offset)
                # Terminate inside the rolled arch. The outer edges of
                # the sash end on the horizontal return of the stone sill.
                top = spring+rise*(1-(offset/93)**2)**.5
                m.beam((x, .48, -.09), (x, .48, top), 2.06, 4.68, Y, IRON, .29)
    m.section("column and impost")
    # Two different courses. The painted console behind the shaft is
    # at rows 233..260, below the feet of the archivolts. Break the
    # shaft here with a returned course tied into the transom.
    rail = above(255)
    profile = [(0, 7.69), (5.38, 7.69), (7.81, 5.18),
               (rail-5, 5.18), (rail-1, 7.34), (rail+4.8, 7.34),
               (rail+6, 5.83), (spring-5.9, 5.83),
               (spring-4, 6.97), (spring+1, 6.97), (spring+2, 7.93)]
    if not q:
        profile[-3:-3] = [(spring-5.52, 6.28), (spring-4.54, 6.28)]
        profile[4:4] = [(rail-3.8, 6.34), (rail-3.11, 6.34)]
        profile[2:2] = [(6.05, 6.27), (6.24, 6.9), (7.01, 6.9)]
    m.turn((0, -.68, 0), profile, STONE, (14, 9, 7)[q])
    m.box((0, 1.37, spring+2.91), (17.51, 7.88, 2.37), STONE, .47)
    m.box((0, 2.47, rail+1.75), (16.93, 6.61, 6.88), STONE, .48)
    if not q:
        # Quirk and projecting fillet, round the corners in plan.
        for dz in (-1.17, 4.21):
            m.box((0, 3.46, rail+dz), (17.29, 7.68, 1.4), STONE, .52)
    if q < 2:
        m.section("drips")
        # Return the outside ends into the wall on matching stone
        # springers. The backs of the castings bed into the template.
        for sign in (-1, 1):
            m.box((sign*82.67, 1.92, spring+2.35),
                  (9.36, 5.55, 3.59), STONE, .54)
            m.box((sign*82.67, .86, spring-1.28),
                  (7.76, 4.31, 3.98), STONE, .37)
        for u in (135.5, 376.5):
            # The two weatherings die against the central abacus without
            # colliding with one another. No full arch across a doorway.
            path = [(along(u)+39.50*cos(a), 1.5, spring+29.4*sin(a))
                    for a in arc((19, 11)[q], .12, pi-.12)]
            m.sweep(path, clip_rect(4.31, 4.56, .75 if not q else 0), Y, STONE)


def bonded(m):
    """Property pending collection. Look through the grille into the actual store."""
    exchange_window(m, notices=False, barred=True)


def exchange_window(m, *, notices, barred=False):
    # At street level +X points left as seen from the pavement. The
    # origin is on the plaster, four inches beyond the survey line.
    q = m.lod
    angle = .9272952180016122  # 3:4:5 spring. R60, clear width 96, rise 24.
    def course(rad, a):
        return rad*sin(a), 56+rad*cos(a)

    def panel(loop, back, face, material, uv_face=None):
        # Clockwise in x,z for an outward normal of +Y. Preserve one UV
        # island across the entire infill, including the arched head.
        m.skin([[Vector((x, y, z)) for x, z in loop] for y in (back, face)], material)
        if uv_face:
            m.charts[-1] = (material, [uv_face(x, z) for x, z in loop])

    if q == 3:
        # One convex studiomdl hull. Follow the projecting sill and the
        # spring line instead of colliding with the air over the ledge.
        panel([(-58, 30), (-58, 94), (-28, 123), (28, 123),
               (58, 94), (58, 30)], .5, 14.5, STONE)
        return
    m.section("stone surround")
    m.box((0, 8, 33), (124, 17, 7), STONE, 1.3)
    if q < 2:
        # A single worn writing slab. Reserve rubble for the receding
        # drip underneath it, not a course of bricks on the desk.
        m.box((0, 9, 37), (128, 19, 2.2), STONE if barred else PLINTH, .66)
        m.box((0, 6, 28.9), (117, 12.6, 2.2), PLINTH, .7)
    for s in (-1, 1):
        # One buried jamb and a relieved face joint at each stone.
        m.box((s*53, 4.1, 65), (10.5, 9, 58), STONE)
        if q < 2:
            for j in range(3):
                m.box((s*53.4, 8.8, 46.6+17*j), (11.3, 5.1, 16.64), STONE, .67)
        m.box((s*53.3, 6.6, 94.5), (16.1, 14.8, 6.2), STONE, 1.3)
    # The arch is sprung from the jambs, not a texture floating over a
    # rectangular lintel. Rays through the centre set every bed joint.
    def segment(a, b, n, profile, mat):
        m.skin([[Vector((x, y, z)) for y, r in profile for x, z in [course(r, t)]]
                for t in arc(n, a, b)], mat)
    segment(-angle, angle, (21, 14, 7)[q],
            [(-.42, 59.4), (8.4, 59.4), (8.4, 70), (-.42, 70)], STONE)
    if q < 2:
        for j in range(7):
            a = angle*(2*j/7-1)
            b = angle*((2*j+2)/7-1)
            v, crown, intrados = (16.4, 76, 55) if j == 3 else (12, 70.12, 59.14)
            bevel = .88
            profile = [(7, intrados), (v-bevel, intrados), (v, intrados+bevel),
                       (v, crown-bevel), (v-bevel, crown), (7, crown)]
            segment(a+.0023, b-.0023, 3 if not q else 2, profile, STONE)
        segment(-angle, angle, 21 if not q else 14,
                [(1, 69.1), (8.69, 69.1), (10, 71.8), (8.84, 72.7), (1, 72.7)], PLINTH)
    # Project the visible face of every dressed stone into the middle
    # course of the quarry sheet. Its outer border contains the joints
    # between blocks. Let the masonry itself form the bed and head joints.
    # Assign per loop so a mitred edge never stretches onto the return.
    for j, (mat, _) in enumerate(m.charts):
        pts = [Vector(m.vertices[i]) for i in m.faces[j]]
        a, b, c = pts[:3]
        n = (b-a).cross(c-a).normalized()
        horizontal = abs(n.z) > max(abs(n.x), abs(n.y))
        side = abs(n.x) > max(abs(n.z), abs(n.y))
        high = min(p.z for p in pts) > 86
        # The sill has its own granite strip. Use a slice clear of the
        # mortar at both the front and back edges of the slab.
        if mat == PLINTH:
            du, dv = .46, .101
        else:
            du = .392 if notices else .432
            dv = .21 if high else .157
        coords = []
        for x, y, z in pts:
            s = y if side else -x
            t = y if horizontal else ((133 if high else 97)-z)
            if barred and mat == STONE and max(p.z for p in pts) < 39:
                # One UV island across the coping, including the bevel.
                # Fold the outer edge down along the same texels.
                v = 112 + 3.15*(y+38.1-z)
                coords.append((.5+s/210., v/512.))
            elif mat == PLINTH:
                coords.append((du+s/154., dv+(y if horizontal else (139-z if high else 43-z))/163.))
            else:
                coords.append((du+s/181., dv+t/188.))
        m.charts[j] = (mat, coords)
    m.section("segmental fanlight")
    bottom = 90 if barred else 36
    back = [(-48.64, bottom), *(course(60.68, a) for a in arc((21, 14, 7)[q], -angle, angle)), (48.64, bottom)]
    panel(back, -.25, 2.3, "wired", lambda x, z: ((66-x)/128., (162-z)/128.))
    segment(-angle, angle, (21, 14, 7)[q],
            [(2.1, 55.7), (7.5, 55.7), (7.5, 59.9), (2.1, 59.9)], WOOD)
    m.box((0, 5.9, 90.61), (96, 7.9, 5.5), WOOD, .82)
    for s in (-1, 1):
        m.box((s*45.7, 5.3, 63.3), (5.3, 6.4, 51.9), WOOD, 1.1)
    if q < 2:
        # Fan spokes meet the inside of the arched sash at R56.
        for a in arc(4, -.75, .75):
            x, z = course(57.1, a)
            m.beam((x*.09, 4.66, 92.2), (x, 4.66, z), 3.87, 1.65, Y, IRON)
        for r in ((6.7, 4.9) if not q else (6.7,)):
            m.round((0, 5.2, 92), (0, 14-r*.89, 92), r, Z, IRON if r > 6 else TIN, 12)
    def rectangle(left, right, base, head, a, b, tex, rect=(.003, .004, .997, .995), rake=0):
        # Top left is on the wearer's right (+X) at this elevation.
        u0, v0, u1, v1 = rect
        pts = [(left, base), (left, head), (right, head+rake), (right, base+rake)]
        panel(pts, a, b, tex)
        m.charts[-1] = (tex, [(u1, v1), (u1, v0), (u0, v0), (u0, v1)])

    if barred:
        # Both bolts sit inside the sash. The aperture is 86 by 51 HU.
        # The gap between adjacent bars cannot accept a player's hull.
        # Preserve the spacing through both LOD changes, dropping collars
        # and reducing the profile before removing any vertical member.
        m.section("baggage grille")
        for i in range(-4, 5):
            x = i*9.54
            if q == 2:
                m.box((x, 5.78, 63.14), (1.80, 1.80, 50.5), IRON)
            else:
                m.round((x, 5.78, 37.89), (x, 5.78, 88.38), .92, Y, IRON)
            if q == 0:
                for h in (47.5, 78.1):
                    m.turn((x, 5.78, h), [(-3, .89), (-1.85, 1.42), (1.85, 1.42), (3, .89)], TIN, 8)
        for h in (47.5, 78.1):
            m.beam((-44.1, 4.15, h), (44.1, 4.15, h), 2.41, 2.9, Y, EDGE, .36)
        if q < 2:
            # The collection slot has been capped from inside. The lip
            # of the old writing ledge is worn away below the catch.
            m.beam((-43.4, 4, 39.2), (43.4, 4, 39.2), 10, 3.12, Y, WOOD, .62)
            m.beam((-24, 11.6, 38.67), (24, 11.6, 38.67), 9.6, 1.8, Y, EDGE, .29)
            m.box((0, 2.7, 43.4), (32.4, 2.3, 8.95), TIN, .34)
        return
    if notices:
        m.section("unclaimed pay and register")
        rectangle(-44, 44, 38, 89, 2.03, 3.95, WOOD, (.013, .08, .234, .54))
        # The schedule and overwritten notices are separately pinned into
        # the centre case. Keep edges on the unprinted strips of paper.
        rectangle(19.4, 40.4, 42, 84, 3.79, 4.55, "dispatch", rake=-.58)
        rectangle(-10.8, 12.3, 59, 84.3, 3.84, 4.61, "newsprint", (.015, .276, .349, .762), .25)
        rectangle(-39.1, -16.9, 47.4, 81.8, 3.77, 4.52, "newsprint", (.715, .111, .974, .804), -1.3)
        if q < 2:
            rectangle(-6, 11, 42.5, 57.7, 3.8, 4.68, "newsprint", (.438, .54, .89, .938), -.71)
            rectangle(-26, -17.5, 43.1, 49, 4.1, 5.06, "newsprint", (.05, .78, .216, .95), -.24)
        m.section("locked frames")
        for pos in (15.8, -13.54):
            m.box((pos, 6, 63.3), (2.51, 6.74, 50.73), WOOD, .52)
        for side in (-1, 1):
            m.box((41.89*side, 6.5, 63.3), (2.1, 5.2, 50.63), IRON, .63)
        for h in (40, 86.5):
            m.box((0, 6.44, h), (85, 6.86, 3.1), WOOD, .36)
        if q == 0:
            for x, z in [(37.7, 81.4), (21.35, 81.8), (-18.3, 78.6),
                         (-36.9, 80), (-2, 56.6), (.33, 82.5), (-23, 47.72)]:
                m.round((x, 3.89, z), (x, 5.44, z), .49, Z, IRON)
            # Two hinges and the latch on the right.
            for z in (48, 77):
                m.box((42, 9.3, z), (5.8, 1.31, 4.21), IRON, .41)
                m.round((43, 10.21, z-3), (43, 10.21, z+3), .91, Y, TIN)
            m.box((-42, 9.47, 62), (5, 1.2, 7.75), IRON)
            m.round((-42, 9.63, 62.5), (-42, 10.95, 62.5), 1.26, Z, EDGE, 10)
        return
    m.section("cash shutter")
    rectangle(-44, 44, 38, 89, 1.94, 3.96, "shutter", (.049, .08, .973, .68))
    # The original inspection grille stops either side of the document
    # opening. Only the folded steel flap is flush with the shutter.
    m.box((0, 5, 48), (29.8, 2.8, 17.8), EDGE, .78)
    m.box((0, 6.76, 46), (25.1, 1.2, 11.2), IRON)
    m.beam((-16, 8.7, 56.64), (16, 8.7, 56.64), 9.5, 2.84, Y, TIN, .73)
    if q < 2:
        m.box((0, 7.46, 45.5), (22, 1, 3.8), EDGE)
        m.beam((-11.3, 8.26, 47.3), (11.3, 8.26, 47.3), 2.3, 1.52, Y, TIN)
        for side in (-1, 1):
            m.box((side*13.69, 7.33, 47), (3, 6.04, 16.4), IRON, .6)
    m.section("pay grille")
    for i in range(-5, 6):
        if q == 2 and not i % 2:
            continue
        u, z = i*7.6, (57 if abs(i) <= 2 else 38)
        m.round((u, 9.98, z), (u, 9.98, 89.5), .96, Y, IRON)
        if not q:
            m.turn((u, 9.98, 0), [(73, 1.18), (74.5, 1.87), (76.7, 1.87), (78.2, 1.18)], TIN, 8)
    m.box((0, 10.72, 58), (94, 2.75, 3.02), IRON, .55)
    if q < 2:
        m.box((0, 8.57, 75.6), (94.5, 1.72, 2.76), IRON, .44)
        m.beam((-33, 13.1, 39.54), (33, 13.1, 39.54), 13.2, 2.19, Y, TIN, .62)


def return_hatch(m):
    """The chemist's street-side case with a rolled sheet-metal hood.

    All depths are measured from the shutter plane. The timber backing,
    stone shelf and body behind the price enamel are solid in Hammer.
    The button only occupies the sliding opening below the green enamel.
    """
    q = m.lod
    m.section("hood and rolled lip")
    n = (22, 12, 7)[q]
    # R78, with a shallow fall to the ends. Form the arched front apron
    # first, then bend a continuous drip rail around the canopy edge.
    profile = [(76*sin(t), 11+76*cos(t)) for t in arc(n, -.49, .49)]
    apron = [(-35.63, 74), *profile, (35.63, 74)]
    m.skin([[Vector((x, y, z)) for x, z in apron] for y in (6.4, 39.7)], EDGE)
    m.skin([[Vector((r*sin(t), y, 11+r*cos(t)))
             for y, r in [(5.6, 75.7), (45, 75.7), (45, 78), (5.6, 78)]]
            for t in arc(n, -.53, .53)], ZINC)
    m.box((0, 30.3, 74.6), (72, 21, 3.06), IRON, .81)
    if q < 2:
        m.sweep([(78*sin(t), 44.81, 11+78*cos(t)) for t in arc(n, -.53, .53)],
                circle(.95, 8 if not q else 5), Y, TIN)
        m.round((0, 38.1, 81), (0, 41.2, 81), 5.22, Z, IRON, 16)
        # The old enamel mark is part of the casting, above the return
        # plate. Half the size of a projecting street sign.
        m.box((0, 41.22, 81), (2.14, 1.04, 7.73), "dressing", .27)
        for x in (-2.41, 2.41):
            m.box((x, 41.14, 81), (2.68, .95, 2.14), "dressing", .25)
    m.section("paired posts")
    for s in (-1, 1):
        x = s*29.78
        m.box((x, 28.7, 54.2), (7.3, 15, 38.6), EDGE, 1.3)
        if q < 2:
            outline = [(34.7, 3.75), (38, 3.75), (39, 3.16), (40, 3.14),
                       (42.1, 2.31), (67, 2.31), (69.7, 3.3), (72, 3.92), (74.4, 3.92)]
            m.turn((x, 36.1, 0), outline, IRON, 12 if not q else 6)
            if not q:
                for z in (41, 68):
                    m.turn((x, 36.1, z), [(-.9, 2.9), (-.37, 3.56),
                            (.37, 3.56), (.9, 2.9)], TIN, 10)
                for z in (38.2, 71.3):
                    m.round((x, 38.1, z), (x, 40.41, z), .71, X, TIN)
    # Recesses beside the travelling steel tray. Do not draw a duplicate
    # face behind the enamel, especially at the lower detail levels.
    m.box((0, 29.48, 65.1), (53.6, 15.92, 19.8), EDGE, .76)
    m.box((0, 31.39, 55.85), (53, 18.72, 1.72), IRON, .43)
    m.box((0, 23.29, 44.8), (52.72, 4.8, 20.2), IRON)
    if q < 2:
        m.section("chute guides")
        for x in (-25.74, 25.74):
            m.box((x, 32, 45.1), (1.16, 16.3, 19.62), TIN, .46)
        m.box((0, 38.8, 35.34), (51.21, 9, 1.01), TIN, .24)
        m.round((-29, 43.18, 33.4), (29, 43.18, 33.4), 1.09, Z, IRON, 10)
        m.section("base moulding")
        for h in (9.15, 28.16):
            m.box((0, 37.24, h), (64.2, 2.61, 1.93), EDGE, .46)
        for x in (-29, 29):
            m.box((x, 37.53, 18.64), (3.73, 2.11, 17.72), IRON, .91)


def vial_press(m):
    """Midpoint of the original sliding face, parented to rx_slot."""
    q = m.lod
    m.section("spring drawer")
    m.box((0, -5.91, 0), (49.8, 9.97, 17.3), EDGE, .76)
    # The rolled face fits inside the guide channel even at full travel.
    rings = []
    for y, w, h in ((-2.32, 49.94, 17.77), (-.71, 49.94, 17.77), (0, 48.56, 16.22)):
        rings.append([Vector((x, y, -z)) for x, z in clip_rect(w, h, 1.31 if q < 2 else 0)])
    m.skin(rings, IRON)
    m.section("bow pull")
    if q == 2:
        m.round((-14.6, 1.34, 0), (14.6, 1.34, 0), 2.2, Z, TIN)
        return
    grip = [(-16, .36, .5), (-16, 2.1, .5), (-15.15, 4.21, .5),
            (-13.22, 5.23, .5), (-10.92, 5.44, .5), (10.92, 5.44, .5),
            (13.22, 5.23, .5), (15.15, 4.21, .5), (16, 2.1, .5), (16, .36, .5)]
    m.sweep(grip, circle(1.47, 10 if not q else 6), Z, TIN)
    for x in (-16, 16):
        m.round((x, -.45, .5), (x, 1.54, .5), 3.18, Z, EDGE, 12)
    if q == 0:
        for x in (-22.11, 22.11):
            for z in (-5.69, 5.69):
                m.round((x, -.33, z), (x, .67, z), .72, Z, TIN)
        # Polished portion at the centre, dark collars at the ends.
        m.round((-10.81, 5.44, .5), (10.81, 5.44, .5), 1.77, Z, WOOD, 12)
        for x in (-10.78, 10.78):
            m.round((x-.73, 5.44, .5), (x+.73, 5.44, .5), 2.02, Z, IRON, 12)


def pocket_pull(m):
    """The pair of grips shares two through-bolts in a four-unit door."""
    q = m.lod
    for side in (-1, 1):
        m.section("inside" if side < 0 else "street")
        m.box((side*2.39, 0, 0), (1.06, 4.66, 20.8), EDGE, .51)
        if q == 2:
            m.box((side*3.52, 0, 0), (2.1, 2.54, 14), IRON)
            continue
        grip = [(side*x, 0, z) for x, z in (
            (2.54, -6.65), (4.09, -6.65), (5.23, -6.19), (5.89, -5.35),
            (6.05, -4.13), (6.05, 4.13), (5.89, 5.35), (5.23, 6.19),
            (4.09, 6.65), (2.54, 6.65))]
        m.sweep(grip, circle(1.02, 10 if not q else 6), Y, IRON)
        if not q:
            for z in (-6.65, 6.65):
                m.round((side*2.77, 0, z), (side*3.72, 0, z), 1.89, Y, TIN, 12)
            for z in (-9.15, 9.15):
                m.round((side*2.74, 0, z), (side*3.19, 0, z), .54, Y, IRON, 6)
            m.round((side*6.05, 0, -4.27), (side*6.05, 0, 4.27), 1.19, Y, WOOD, 12)




def skew_arch(m):
    """Masonry ring of the rail cut, 320 clear, spring 152, rise 64.

    Looking down the freight lane, y=0 is the plane of the abutment.
    Brick infill and the intrados are solid in the BSP. The visible stones
    are individually splayed and seated, never a solid collision hull
    across the open lane.
    """
    q = m.lod
    half_angle = radians(43.60281897)  # atan2(160, 168), radius 232
    m.section("springing blocks")
    for s in (-1, 1):
        x = s * 175
        m.box((x, -6, 18), (31.5, 12.5, 36), PLINTH, 1.6)
        m.box((x, -6.1, 39.5), (31.2, 12.7, 7), STONE, 1.1)
        if q == 2:
            m.box((x, -3.5, 92), (30, 7.5, 98), PLINTH)
        else:
            for i in range(4):
                m.box((x+s*(i % 2), -4.0, 55.25 + i*24.5),
                      (30 + 2*(i % 2), 8.5, 24.48), PLINTH, .83)
        m.box((x, -8, 146.5), (36, 16.5, 11), STONE, .92)
        if not q:
            m.box((x, -8.5, 141.3), (37.5, 17.6, 2.16), PLINTH, .26)

    m.section("voussoirs")
    # The side of the first stone sits in the bearing at the spring.
    # Radial joints separate the wedges up to the keystone.
    count = (19, 19, 9)[q]
    def stone(i, lift, depth, mat):
        a0 = (2*i/count - 1) * half_angle
        a1 = (2*(i+1)/count - 1) * half_angle
        def ring(y, inset):
            # Counterclockwise in XZ gives a normal along -Y.
            def edge(theta, r):
                return Vector((r*sin(theta), y, r*cos(theta)-16))
            d = inset / 232
            return [edge(a0+d, 230+inset), edge(a1-d, 230+inset),
                    edge(a1-d, 254+lift-inset), edge(a0+d, 254+lift-inset)]
        layers = [ring(.4, 0)]
        if not q:
            layers.append(ring(-depth+1.1, 0))
        layers.append(ring(-depth, .84 if not q else 0))
        m.skin(layers, mat)
    for i in range(count):
        key = i == count // 2
        stone(i, 8 if key else 0, 17 if key else 9.5 + i % 2*.62, STONE if key else PLINTH)
    m.section("drip course")
    def path(r, y):
        return [(r*sin(a), y, r*cos(a)-16) for a in arc(count, -half_angle, half_angle)]
    m.sweep(path(255, -5.75), clip_rect(12, 4.6, .7 if not q else 0), Y, STONE)
    if q == 2:
        return
    for s in (-1, 1):
        # The outer stones land on a haunch above the straight jamb.
        m.box((s*169.2, -3.7, 158), (18.8, 7.9, 13), PLINTH, .58)
    m.sweep(path(232, -6.8), clip_rect(14, 3.7, .56 if not q else 0), Y, IRON)
    if q:
        return
    m.section("iron ties")
    for s in (-1, 1):
        x = s*174
        m.box((x, -4.2, 210), (12, 9, 21), IRON, 1.1)
        m.round((x, -8, 210), (x, -14, 210), 3.65, Z, TIN, 6)
        for z in (203, 217):
            m.round((x, -8.5, z), (x, -10.1, z), 1.13, Z, TIN, 6)


def pump_lantern(m):
    """Hipped zinc roof with a louvred exhaust turret on the old outfall.

    The masonry octagon is 332 across the flats. The model origin sits on
    its top. The projecting gutter and the iron shoes sit below the copper
    ribs. The cap is a silhouette from the power line across the basin.
    """
    q = m.lod
    c = (0, 0, 0)
    angle = pi/8

    def bell(profile, mat):
        m.turn(c, profile, mat, n=8, angle=angle)

    m.section("bearing")
    if q != 2:
        bell(((-7, 181), (-3, 184), (0, 185), (4, 188)), STONE)
    bell(((1, 190), (6, 202), (11, 202)), IRON)
    if q == 0:
        bell(((7, 201), (11, 207), (15, 207), (16, 203)), TIN)
    m.section("standing seams")
    bell(((11, 201), (21, 187), (83, 61), (95, 54)), ZINC)
    if q != 2:
        for i in range(8):
            a = angle+i*pi/4
            n = Vector((cos(a), sin(a), 0))
            tangent = Z.cross(n)
            m.sweep([n*r + Z*z for r, z in ((202, 12), (187, 21), (61, 83), (54, 96))],
                    clip_rect(3, 4, .65 if q == 0 else 0), tangent, TIN)
            if q == 0:
                r = i*pi/4
                n = Vector((cos(r), sin(r), 0))
                tangent = Z.cross(n)
                for x in (-51, 0, 51):
                    e = n*166 + tangent*x
                    m.sweep([e+Z*(-24), e+n*4-Z*15, e+n*15+Z*3],
                            clip_rect(6, 9, 1), tangent, IRON)
    m.section("ventilator")
    bell(((88, 55), (93, 62), (99, 62)), IRON)
    bell(((99, 46), (144, 46)), EDGE)
    if q != 2:
        for z in range(99, 141, 6 if q == 0 else 10):
            bell(((z, 52), (z+1, 52), (z+5, 46)), TIN)
        for i in range(8):
            a = angle+i*pi/4
            n = Vector((cos(a), sin(a), 0))
            m.beam(n*51+Z*95, n*51+Z*145, 5, 6, Z.cross(n), IRON, 1)
    bell(((142, 57), (147, 65), (150, 65)), IRON)
    bell(((150, 65), (160, 41), (193, 12), (198, 8)), ZINC)
    if q == 0:
        m.turn(c, ((196, 9), (204, 8), (210, 4), (216, 7),
                   (222, 6), (226, 2.7), (252, 1)), IRON, 10)
    else:
        m.turn(c, ((197, 6), (215, 5), (246, 1.4)), IRON, 6)


def seed_frame(m):
    """Dismantled cold frame. Hoops and the old crank remain over one bed.

    The raised soil and barrel have separate collision. There is no sheet
    between the hoops. The operator winds the mat onto the ridge roller.
    """
    q = m.lod
    m.section("sleepers")
    for s in (-1, 1):
        m.beam((-114, s*51, 9), (114, s*51, 9), 5, 17.8, Y, "sleeper", .8)
        m.beam((s*106, -48.5, 9), (s*106, 48.5, 9), 5, 17.8, X, "sleeper", .65)

    m.section("ribs")
    for x in (-105, -54, -5, 52, 105):
        if q == 2 and x in (-54, 52):
            continue
        if x != 52:
            path = [(x, cos(a)*51, 30+sin(a)*43) for a in arc((12, 9, 6)[q], 0, pi)]
            m.sweep([(x, 51, 16), *path, (x, -51, 16)],
                    circle(1.2 if not q else 1.6, (6, 4, 4)[q]), X, TIN)
        elif q < 2:
            # Damaged end has been tied down to keep it out of the path.
            m.sweep([(x, -51, 16), (x, -51, 26), (49, -46, 48),
                     (44, -41, 56), (38, -18, 68), (35, 0, 73)],
                    circle(1.25, 6 if not q else 4), X, TIN)
        if q == 0:
            for s in (-1, 1):
                m.box((x, s*54, 10), (4, 1.8, 17), IRON)
                for z in (5, 15):
                    m.round((x, s*54, z), (x, s*55.7, z), .83, X, TIN, 6)
    m.section("roller")
    m.round((-117, 0, 75), (129, 0, 75), 2.1, Y, IRON)
    m.turn((0, 0, 75), [(-100, 5), (-93, 7), (-42, 6), (64, 8),
                        (83, 7), (98, 7)], "dressing", (10, 8, 5)[q], axes=(Y, Z, X))
    if q != 2:
        for x in (-80, 66):
            m.round((x-1, 0, 75), (x+1, 0, 75), 8.45, Y, IRON)
        m.sweep([(128, 0, 75), (129, 3, 75), (129, 5, 73),
                 (129, 8, 65), (131, 8, 65), (139, 8, 65)], circle(1.45, 5), Y, TIN)
        m.round((132, 8, 65), (142, 8, 65), 2.1, Y, WOOD)


def allotment_eaves(m):
    """Veranda, downspout and short flue of the railway allotment hut.

    The two 2:3 pitches meet 164 HU above the floor. The original rafters
    carry the apron roof added over the front stoop. Structural collision
    is on the two slopes, posts, apron and walls in the map.
    """
    q = m.lod
    m.section("bargeboards")
    for s in (-1, 1):
        for x in (-109, 109):
            m.beam((x, 0, 166), (x, 93*s, 104), 4, 12, X, "joinery", .75)
            if q == 0:
                m.beam((x+s*.1, 0, 171), (x+s*.1, 95*s, 107.67), 6.5, 2, X, ZINC)
            if s == 1 and q != 2:
                # King post tenoned into the tie, paired braces behind it.
                m.beam((x, -59, 121), (x, 59, 121), 4.25, 5, X, "joinery")
                m.box((x, 0, 141), (4.75, 5, 35), "joinery")
                for r in (-1, 1):
                    m.beam((x, 0, 142), (x, r*30, 122), 3.5, 4, X, WOOD)
                if q == 0:
                    m.turn((x, 0, 102), ((0, 1), (3, 3), (6, 2), (12, 2.5),
                                        (13, 4), (16, 4), (18, 3)), "joinery", 8)
        m.beam((-112, 2*s, 171), (112, 2*s, 171), 5.75, 2, Vector((0, s*3, -2)), ZINC)
    m.section("veranda")
    m.beam((-106, 131, 89), (106, 131, 89), 6.5, 6, Y, "joinery")
    for x in (-88, 88):
        if q == 2:
            m.box((x, 131, 43), (6, 6, 86), "joinery")
        else:
            m.turn((x, 131, 0), ((0, 5), (22, 5), (23, 4.2), (25, 4.8), (26, 4),
                                 (54, 3), (55, 4), (57, 4), (58, 3), (69, 4), (71, 4.9),
                                 (86, 4.9)), "joinery", 8 if q == 0 else 4, pi/4)
            m.beam((x, 131, 66), (x*.73, 131, 87), 3, 5, Y, "joinery", .5)
            m.beam((x, 131, 74), (x, 98, 100), 3, 4.5, X, "joinery", .4)
    if q == 0:
        for x in (-92, -46, 0, 46, 92):
            m.beam((x, 72, 103), (x, 143, 90.3), 3, 4, X, WOOD, .35)

    m.section("rain barrel")
    m.beam((-105, 143.5, 90.5), (106, 143.5, 90.5), 4, 5, Y, "joinery")
    if q < 2:
        lip = [(4.5*cos(a), 4.5*sin(a)) for a in arc(7, pi, 2*pi)]
        # U section is built as rolled strips. The outlet ends over the cask.
        for (u, v), (i, j) in zip(lip, lip[1:]):
            m.beam((-106, 150+(u+i)/2, 94+(v+j)/2),
                   (106, 150+(u+i)/2, 92.7+(v+j)/2),
                   2.09, .6, Vector((0, i-u, j-v)), TIN)
        m.sweep([(92, 150, 89), (92, 150, 82), (92, 138, 75), (92, 133, 69),
                 (92, 133, 51), (97, 133, 46), (112, 133, 46)],
                circle(2.2, 8 if q == 0 else 5), Vector((1, -1, 0)), TIN)
        if q == 0:
            for t in (57, 66):
                m.round((92, 133, t), (92, 133, t+1.3), 2.75, Y, ZINC)
    m.section("woodstove")
    m.turn((61, -36, 0), ((111, 4.95), (116, 4.95), (117, 4), (197, 4), (198, 5), (202, 5)), IRON, 10 if not q else 6)
    m.turn((61, -36, 0), ((207, 9), (209, 9), (214, 1)), TIN, 10 if not q else 6)
    if q < 2:
        for d in (-1, 1):
            m.box((61+d*4, -36, 205), (1, 2, 9), TIN)
        m.turn((61, -36, 0), ((140, 11), (153, 6), (157, 6)), TIN, 10)
        m.turn((61, -36, 0), ((172, 4.6), (174, 4.6)), TIN, 8)


def cable_chase(m):
    """One 246 HU rack of the paired conduits in the old railway subway.

    Local +Y is into the wall. The feet sit on Y=0. Each station carries
    one union, so an installed row has a single socket over every joint.
    The weight sits in two steel saddles with cast lugs and hex studs.
    """
    q = m.lod
    run = (Y, Z, X)
    m.section("draw_tubes")
    for z, r, metal in ((6,3.25,TIN), (-6,2.25,IRON)):
        m.round((-123 if q == 2 else -122.8,-8,z), (123 if q == 2 else 122.8,-8,z), r, mat=metal, n=12)
        if q == 2:
            continue
        def socket(x, radius, length, finish):
            w = .5*length
            profile = [(-w,radius-.48),(-w+.6,radius),(w-.6,radius),(w,radius-.48)]
            if q:
                profile = [(-w,radius),(w,radius)]
            m.turn((x,-8,z), profile, finish, (12,7)[q], axes=run)
        socket(-122.9, r+1.08, 7.4, ZINC)
        if not q:
            socket(-119, r+.59, 2, TIN)
            socket(-126.8, r+.59, 2, TIN)
    m.section("brackets")
    for x in (-86,37):
        m.box((x,-.75,0), (5.2,1.5,28), IRON, .26)
        if q == 2:
            continue
        for z, r in ((6,3.25),(-6,2.25)):
            m.box((x,-4,z), (3,6,3.8), IRON)
            m.round((x-1.6,-8,z), (x+1.6,-8,z), r+.58, mat=ZINC, n=12)
        if not q:
            for z in (-11,11):
                m.turn((x,-1.41,z), ((0,1.07),(1.25,1.07),(1.38,.86)),
                       TIN, 6, axes=(X,Z,-Y))


def kitchen_canopy(m):
    """Riveted extraction canopy over the old free-standing gas range.

    The datum is the back wall, 98 units above the tiled floor. The
    transition is folded from a single sheet. Its round takeoff lines
    up with a service opening in the joists.
    """
    q = m.lod
    m.section("folded_skirt")
    def flange(z, depth, width, reach):
        return [Vector((u-reach, v, z))
                for u, v in clip_rect(depth, width, 2.2 if q < 2 else 0)]
    profile = [flange(0, 55, 79, 28), flange(5.5, 55, 79, 28),
               flange(22, 25, 29, 19)]
    m.skin(profile, TIN)
    m.turn((-19, 0, 0), ((22, 10), (46, 10)), ZINC, (18, 10, 6)[q])
    if q == 2:
        return
    m.section("angle_iron")
    # Hem, two suspension rods with sleeves, and the duct spigot.
    m.skin([flange(z, 56, 80, 28.2) for z in (1, 2.3)], EDGE)
    for v in (-36, 36):
        m.round((-51,v,5.6), (-51,v,46), .65, X, IRON, 8)
        if not q:
            for z in (6, 43):
                m.turn((-51,v,0), ((z,1.4), (z+2.5,1.4)), TIN, 7)
    for z in (22.2, 42):
        m.turn((-19,0,0), ((z,10.7), (z+1.4,10.7)), EDGE, (18,10)[q])
    m.section("baffles")
    m.box((-27,0,-.35), (43, 65, .75), IRON)
    if not q:
        for x in range(-45, -6, 4):
            m.beam((x,-32.5,-1), (x,32.5,-1), 1.2, 1.4, X, TIN)
        for y in (-21, 21):
            m.beam((-55.85,y,5.35), (-31.7, y*.66,22.25), 1.2, .7, Y, ZINC)
        for y in range(-35, 36, 7):
            m.round((-55.55,y,4.2), (-56.23,y,4.2), .52, Y, IRON, 6)


def wash_trays(m):
    """A short stack of pressed trays and tin bowls, for the return end."""
    q = m.lod
    m.section("rolled_rims")
    def rim(z, inc):
        pts = []
        for j, (x, y) in enumerate(((5.6,8),(-5.6,8),(-5.6,-8),(5.6,-8))):
            for a in arc((3,1,1)[q], j*pi/2, (j+1)*pi/2):
                pts.append(Vector((x+inc*cos(a),y+inc*sin(a),z)))
        return pts
    profile = [rim(0, .79)]
    if q < 2:
        for z in (.76, 1.55, 2.34):
            profile.extend((rim(z,1.87), rim(z+.21,1.86), rim(z+.26,1.47)))
    profile.extend((rim(3.16, 1.94), rim(3.42,1.9), rim(3.46,1.49), rim(2.81,.71)))
    m.skin(profile, TIN)
    m.section("blue_lips")
    for y, count in ((-4.4,4),(4.4,2)):
        h = 2.81
        shape = [(h,2.4)]
        for i in range(count):
            h += 2.85 if i == 0 else 1.19
            if i == count-1 or q == 0:
                shape.extend(((h-.5,3.53),(h-.19,3.72),(h,3.72)))
            if i < count-1 and q == 0:
                shape.append((h+.04,3.19))
        shape.extend(((h+.025,3.32),(h-2.42,2.15)))
        m.turn((1.05,y,0), shape, "dressing", (14,8,6)[q])
        if q < 2:
            m.sweep([(1.05+x,y+v,h-.14) for x,v in circle(3.71, (14,8)[q])],
                    clip_rect(.25, .12), Z, EDGE, closed=True)
    if not q:
        # Two spoons set down against the returned bowls.
        for x,y in ((-3.58,1.2), (-5.35,-1.2)):
            m.beam((x-.16,-5+y,2.96), (x,1.6+y,3.16), .65, .27, X, EDGE, .08)
            m.turn((x,2.7+y,0), ((2.92,.44),(3.31,1.13),(3.41,1.08),(3.16,.46)),
                   EDGE, 9, axes=(X*.65,Y*1.31,Z))


def create(folder, keys):
    bpy.ops.wm.read_factory_settings(use_empty=True)
    scene = bpy.context.scene
    scene.unit_settings.system = 'NONE'
    scene.name = "Western | joinery schedule"
    for name, (tex, _) in SURFACES.items():
        mat = bpy.data.materials.new("west_"+name)
        mat.diffuse_color = (*COLOUR[name], 1.)
        mat["source_texture"] = tex
    cuts = {}
    folder.mkdir(parents=True, exist_ok=True)
    (folder/"still.smd").write_text(REST, encoding="ascii", newline="\n")
    for j, key in enumerate(keys):
        if key.startswith("quarry_"):
            import quarry_iron
            draw = getattr(quarry_iron, key)
        elif key in ("parcel_scale", "claim_tag"):
            import west_scale
            draw = getattr(west_scale, key)
        elif key in ("issue_screen", "issue_cradle"):
            draw = getattr(issue_display, key)
        elif key in ("bearing_girder", "issue_plate", "issue_barrier", "issue_standard"):
            import viaduct_cast
            draw = getattr(viaduct_cast, key)
        elif key.startswith("switch_"):
            import exchange_iron
            draw = getattr(exchange_iron, key)
        elif key.startswith("hotel_"):
            import hotel_cast
            draw = getattr(hotel_cast, key)
        elif key.startswith("studio_"):
            import studio_cast
            draw = getattr(studio_cast, key)
        elif key=="blue_tie":
            from rank_garden import apron_knot as draw
        elif key=="cab_column":
            draw = lambda m: bill_column(m, street=True)
        elif key=="cab_garden":
            from rank_garden import cab_garden as draw
        elif key=="notice_frame":
            from requisition import notice_frame as draw
        elif key.startswith("news_"):
            import evening_post
            draw = getattr(evening_post, key)
        elif key.startswith("booking_"):
            import booking_iron
            draw = getattr(booking_iron, key)
        elif key == "writing_desk":
            import hall_desk
            draw = hall_desk.writing_desk
        elif key in ("dial_hour", "dial_minute"):
            import station_clock
            draw = getattr(station_clock, key)
        elif key in ("stair_loop", "service_rail"):
            import west_stairs
            draw = getattr(west_stairs, key)
        elif key == "duty_board":
            import west_duty
            draw = west_duty.duty_board
        elif key == "heating_return":
            import west_heating
            draw = west_heating.heating_return
        elif key.startswith("drying_"):
            import drying
            draw = getattr(drying, key)
        elif key.startswith("gantry_"):
            import gallery_iron
            draw = getattr(gallery_iron, key)
        elif key.startswith("bank_"):
            import bank_cast
            draw = getattr(bank_cast, key)
        elif key.startswith("quay_"):
            import quay_joinery
            draw = getattr(quay_joinery, key)
        elif key.startswith("water_"):
            import water_iron
            draw = getattr(water_iron, key)
        elif key.startswith("keeper_"):
            import keeper_joinery
            draw = getattr(keeper_joinery, key)
        else:
            draw = (lambda m: fan(m, int(key[3:]))) if key.startswith("fan") else globals()[key]
        label = "west_"+key
        collection = bpy.data.collections.new(key)
        scene.collection.children.link(collection)
        counts = []
        for level, suffix in enumerate(("", "_1", "_2", "_phys")):
            if level == 3 and not PROFILES[key][2]:
                break
            work = Work(collection, label+suffix, level)
            draw(work)
            counts.append(work.export(folder))
            # Offset only the Blender layout. Models stay in the local space
            # of their fixing points, also after exporting an individual mesh.
            for ob in work.objects:
                ob.location = (1024*(j % 3), 640*(j//3), 0)
                ob["model_origin"] = tuple(ob.location)
        cuts[key] = counts
        print(key, counts, flush=True)
    target = Vector((min(2, len(keys)-1)*512, (len(keys)-1)//3*320, 100))
    for area in bpy.context.screen.areas:
        if area.type == 'VIEW_3D':
            sp = area.spaces.active
            sp.region_3d.view_distance = 2450 if len(keys) > 1 else 510
            sp.region_3d.view_location = target
            sp.clip_end = 20000
            sp.shading.color_type = 'MATERIAL'
            sp.overlay.show_floor = False
    bpy.context.preferences.filepaths.save_version = 0
    bpy.ops.wm.save_as_mainfile(filepath=str(folder/"western.blend"), compress=True)
    (folder/"cutlist.json").write_text(json.dumps(cuts, indent=2)+"\n", encoding="ascii")


if __name__ == "__main__":
    args = sys.argv[sys.argv.index("--")+1:] if "--" in sys.argv else sys.argv[1:]
    create(Path(args[0]), args[1:] or list(PROFILES))
