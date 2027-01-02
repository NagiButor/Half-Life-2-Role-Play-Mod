"""Headless Blender workshop for the dressmaker's case at Terez."""
from __future__ import annotations

import json
from math import cos, sin, pi
from pathlib import Path
import sys

import bpy
from mathutils import Vector
sys.path.insert(0,str(Path(__file__).resolve().parent))
import station_iron as shop
from station_iron import Work, X, Y, Z, clip_rect, circle
from tailor_case import (BONES, SEAM, HINGE, LOCK, PIN, WIDTH, DEPTH, Z0,
                         FRAMES, FPS, PALETTE, pose, skeleton, uv)


def rounded(x,y,r,n):
    for i,(sx,sy) in enumerate(((1,1),(-1,1),(-1,-1),(1,-1))):
        for j in range(n+1):
            a = pi*.5*(i+j/n)
            yield ((x-r)*sx+r*cos(a),(y-r)*sy+r*sin(a))


def cut(mat,u,v,span_u,span_v):
    return uv(mat,u/max(span_u,.01),v/max(span_v,.01))


def plate(m,centre,a,b,r,h,mat,n=2):
    x,y,z = centre
    q = [Vector((x+i,y+j,z)) for i,j in rounded(a,b,r,n)]
    m.skin([q,[p+Z*h for p in q]],mat)
    # The shipping marks read from -Y, even when the right-hand edge
    # of the ticket has been tucked under the restraining band.
    for k in (-1,-2):
        m.charts[k] = (mat,[uv(mat,(m.vertices[i][0]-x+a)/(2*a),
                            1-(m.vertices[i][1]-y+b)/(2*b)) for i in m.faces[k]])


def frame(m,profile,mat):
    n = (4,2,1)[m.lod]
    m.skin([[Vector((x,y,z)) for x,y in rounded(WIDTH-d,DEPTH-d,1.38-d,n)]
            for d,z in profile],mat,closed=True)


def foot(m):
    m.section("base.foot")
    if m.lod == 3:
        rings = [[Vector((x,y,z)) for x,y in rounded(a,b,1.25,1)] for a,b,z in
                 ((WIDTH-.29,DEPTH-.29,0.), (WIDTH,DEPTH,.61),
                  (WIDTH,DEPTH,SEAM-.03))]
        m.skin(rings,"hide")
        return
    if m.lod != 2:
        for x in (-8.22,8.22):
            for y in (-4.61,4.61):
                m.turn((x,y,0.),[(0.,.32),(.15,.47),(.4,.48)],"black",8 if not m.lod else 6)
    plate(m,(0,0,.34),10.19,6.24,1.31,.4,"hide",2 if m.lod==0 else 1)
    m.section("base.gusset")
    frame(m,[(.17,.36),(0,.65),(0,SEAM-.1),(.48,SEAM-.1),(.48,.36)],"hide")
    frame(m,[(-.09,SEAM-.42),(-.09,SEAM-.025),(.57,SEAM-.025),(.57,SEAM-.42)],"binding")
    if not m.lod:
        frame(m,[(.45,.74),(.45,SEAM-.36),(.58,SEAM-.36),(.58,.74)],"lining")
        frame(m,[(-.055,.61),(-.055,.81),(.09,.81),(.09,.61)],"piping")
    plate(m,(0,0,.7),9.97,6.04,1.04,.18,"liner",2 if not m.lod else 1)
    m.section("base.mounts")
    for s in (-1,1):
        m.box((s*LOCK,-6.636,3.73),(2.01,.32,1.67),"brass",.105)
        m.box((s*LOCK,-6.849,3.83),(1.4,.21,1.06),"binding",.09)
        if not m.lod:
            m.round((s*LOCK,-6.88,4.015),(s*LOCK,-7.11,4.015),.24,Z,"brass")
            for shift in (-.72,.72):
                m.round((s*LOCK+shift,-6.78,3.14),(s*LOCK+shift,-6.851,3.14),.082,Z,"black",6)
        m.box((s*3.29,-6.66,2.93),(1.41,.37,1.04),"brass",.11)
        m.round((s*3.29,-6.78,2.91),(s*3.29,-7.46,2.91),.25,Z,"binding")
    # Folded, moulded carrying handle. It has a narrow throat, a thicker
    # palm rest and two swivels with enough space behind the fingers.
    m.section("base.grip")
    shape=[(-3.29,-7.03,2.9),(-3.23,-7.61,2.48),(-2.71,-8.04,1.91),
           (-1.94,-8.23,1.71),(1.94,-8.23,1.71),(2.71,-8.04,1.91),
           (3.23,-7.61,2.48),(3.29,-7.03,2.9)]
    if m.lod:
        shape=[shape[k] for k in (0,2,5,7)]
    m.sweep(shape,clip_rect(.52,.64,.134 if m.lod==0 else 0),Z,"binding")
    if m.lod == 0:
        m.beam((-2.,-8.23,1.71),(2.,-8.23,1.71),.82,.68,Y,"piping",.18)
        for s in (-1,1):
            m.beam((1.76*s,-8.23,1.71),(1.94*s,-8.23,1.71),.91,.725,Y,"brass",.2)


def seam(m, documents=True):
    m.section("cover.gusset")
    frame(m,[(0,SEAM+.09),(0,6.62),(.22,6.86),(.54,6.86),(.54,SEAM+.09)],"hide")
    frame(m,[(-.09,SEAM+.019),(-.09,SEAM+.38),(.61,SEAM+.38),(.61,SEAM+.019)],"binding")
    # Lining, then the shallow padded board. Both sit in a stitched welt.
    plate(m,(0,0,6.27),9.92,5.97,1.06,.36,"liner",2 if m.lod==0 else 1)
    plate(m,(0,0,6.59),10.13,6.18,1.21,.53,"lid",(4,2,1)[m.lod])
    if not m.lod:
        frame(m,[(.055,6.73),(.16,7.02),(.34,7.02),(.34,6.73)],"piping")
        for s in (-1,1):
            m.round((s*6.93-1.16,HINGE,SEAM),(s*6.93+1.16,HINGE,SEAM),.27,Y,"brass")
            m.box((s*6.93,6.56,5.55),(2.12,.25,1.24),"binding",.08)
            m.box((s*6.93,6.7,5.42),(1.42,.13,.96),"brass",.045)
    # A corner repair and the curb of an earlier address label.
    m.section("cover.address")
    plate(m,(3.81,-1.94,7.115),3.09,1.86,.22,.051,"binding",1)
    plate(m,(3.81,-1.94,7.16),2.82,1.62,.141,.056,"stamp",1)
    if m.lod != 2:
        for s in (-1,1):
            plate(m,(s*8.22,0,7.11),.58,5.81,.21,.11,"binding",1)
            if not m.lod:
                for sign in (-1,1):
                    m.round((s*8.22,5.12*sign,7.21),(s*8.22,5.12*sign,7.28),.13,Y,"brass",7)
        # An elastic pocket for chalk and the square. This is on the
        # inside of the cover and travels rigidly with it.
        m.section("cover.pocket")
        plate(m,(0,2.95,5.82),8.77,2.54,.47,.48,"lining",1)
        m.box((0,.53,5.84),(17.53,.29,.34),"binding",.07)
        for i in ((-1,1) if documents else ()):
            plate(m,(-6.+i*1.15,-.62,5.97),.89,2.62,.14,.104,"chalk" if i==1 else "hem",1)
        for x in (2.3,4.88):
            m.box((x,-.94,5.895),(.57,6.87,.24),"binding",.065)
            m.round((x,-3.9,5.91),(x,-3.9,5.72),.16,Y,"brass",7)
    for sign,name in ((-1,"left"),(1,"right")):
        x = sign*LOCK
        m.section("cover.catch_"+name)
        m.box((x,-6.66,5.87),(1.96,.4,1.23),"brass",.134)
        m.round((x-.99,-6.92,PIN),(x+.99,-6.92,PIN),.186,Z,"brass",8)
        m.section(name+".tongue")
        # Fold-out clasp. Leave a real opening for the lower keeper.
        if m.lod:
            m.box((x,-7.077,4.72),(1.29,.16,1.54),"brass")
        else:
            edge=[(x+i,-7.12,z) for i,z in
                  ((-.54,5.46),(-.54,3.86),(-.31,3.56),(.31,3.56),(.54,3.86),(.54,5.46))]
            m.sweep(edge,clip_rect(.155,.258,.054),Y,"brass")
            m.box((x,-7.102,4.98),(1.17,.185,.71),"brass",.045)


def spools(m):
    # A card of thread and two wooden spools, below the swept volume of
    # the pocket. Fixed fittings, not additional takeable quest items.
    if m.lod >= 2:
        return
    m.section("base.fittings")
    m.box((-1.02,0,2.08),(.29,11.99,2.52),"binding",.09)
    m.box((4.49,0,2.08),(10.9,.29,2.52),"binding",.08)
    plate(m,(-5.48,.13,.85),4.07,5.53,.8,1.42,"chalk",2 if not m.lod else 1)
    plate(m,(-5.62,.13,2.22),3.95,5.21,.68,.44,"liner",1)
    for i,tone in enumerate(("hem","chalk")):
        a,b = 2.09+i*5.17,2.73
        count=12 if not m.lod else 6
        m.turn((a,b,.82),[(0.,1.59),(.39,1.59),(.41,1.21),(2.98,1.21),
                           (3.,1.59),(3.26,1.59)],"piping",count)
        m.turn((a,b,1.18),[(0.,1.28),(.19,1.43),(2.47,1.43),(2.6,1.31)],tone,count)
        if not m.lod:
            m.round((a,b,4.06),(a,b,4.11),.4,Y,"black",10)
    plate(m,(4.38,-3.09,.85),4.63,2.24,.63,.71,"hem",2)
    if not m.lod:
        # A well used tape measure. The brass tab lies on the outer fold.
        for i in range(3):
            q=.24*i
            m.turn((3.94,-3.07,1.51+q),[(0.,1.76-.09*i),(.22,1.77-.09*i)],"chalk",14)
        m.box((6.55,-4.28,1.76),(3.51,.61,.39),"chalk",.11)
        m.box((8.29,-4.28,1.77),(.63,.78,.4),"brass",.09)
        for x in (6.34,6.72,7.1,7.48):
            m.box((x,-4.18,1.955),(.066,.36,.067),"black")


def ticket(m):
    m.section("base.counterfoil")
    plate(m,(-5.48,-.82,2.661),3.53,2.36,.086,.077,"docket",1)


def export(m,folder,axes,material):
    m.flush()
    out=[skeleton([0])+"triangles"]
    count=0
    for obj in m.objects:
        ob_name = obj.name[len(m.name)+1:].split('.')[0]
        bone = next(i for i,joint in enumerate(BONES) if joint[0]==ob_name)
        mesh = obj.data
        for v in mesh.vertices:
            v.co.z += Z0
        mesh.update()
        mesh.calc_loop_triangles()
        layer = mesh.uv_layers[0].data
        corner = [q.vector.copy() for q in mesh.corner_normals]
        for tri in mesh.loop_triangles:
            if tri.area < 1.e-6:
                raise ValueError(f"Degenerate triangle {obj.name} at {tri.center}")
            out.append(material)
            for v,loop in zip(tri.vertices, tri.loops):
                co = mesh.vertices[v].co
                normal = corner[loop]
                if tri.normal.dot(normal)<.04:
                    raise ValueError(f"Normal in {obj.name} at {tri.center}")
                out.append("%d %.6f %.6f %.6f %.6f %.6f %.6f %.6f %.6f" %
                           (bone,*co,*normal,*layer[loop].uv))
            count+=1
        obj.parent=axes[bone]
        obj.matrix_parent_inverse=axes[bone].matrix_world.inverted()
    (folder/(m.name+".smd")).write_text("\n".join(out+["end",""]),encoding="ascii",newline="\n")
    return count


def create(folder, *, name="tailor_case", title="West parcels | 114", palette=PALETTE,
           contents=spools, docket=ticket, documents=True):
    material = name
    bpy.ops.wm.read_factory_settings(use_empty=True)
    shop.uv=cut
    scene = bpy.context.scene
    scene.name=title
    for key,rgb in palette.items():
        mat=bpy.data.materials.new("west_"+key)
        mat.diffuse_color=(*(c/255 for c in rgb),1.)
    axes=[]
    for name,parent,pos in BONES:
        hub=bpy.data.objects.new(name,None)
        scene.collection.objects.link(hub)
        if parent!=-1:
            hub.parent=axes[parent]
        hub.location=pos
        hub.empty_display_size=.7
        axes.append(hub)
    bpy.context.view_layer.update()
    counts={}
    for i,tag in enumerate(("case","case_1","case_2","base","ticket")):
        m=Work(scene.collection,tag,0 if i==4 else i)
        if i==4:
            docket(m)
        else:
            foot(m)
            if i!=3:
                seam(m,documents)
                contents(m)
        counts[tag]=export(m,folder,axes,material)
    scene.frame_start,scene.frame_end=1,FRAMES*2+31
    scene.render.fps=FPS
    for n,hub in enumerate(axes[1:],1):
        for closing in (False,True):
            for frame in range(FRAMES+1):
                hub.rotation_euler.x=pose(frame,closing)[n]
                hub.keyframe_insert(data_path="rotation_euler",index=0,frame=frame+1+closing*(FRAMES+30))
    for label,t in (("Clasp",2),("Raised",FRAMES+1),("Return",FRAMES+31),("Latch",FRAMES+50)):
        scene.timeline_markers.new(label,frame=t)
    scene.frame_set(FRAMES+1)
    for area in bpy.context.screen.areas:
        if area.type == 'VIEW_3D':
            view=area.spaces.active
            view.region_3d.view_distance=37
            view.region_3d.view_location=(0,0,-1)
            view.shading.color_type='MATERIAL'
            view.overlay.show_floor=False
    bpy.context.preferences.filepaths.save_version=0
    bpy.ops.wm.save_as_mainfile(filepath=str(folder/(material+".blend")),compress=True)
    (folder/"cutlist.json").write_text(json.dumps(counts,indent=2)+"\n",encoding="ascii")


if __name__=="__main__":
    args = sys.argv[sys.argv.index("--")+1:] if "--" in sys.argv else sys.argv[1:]
    create(Path(args[0]))
