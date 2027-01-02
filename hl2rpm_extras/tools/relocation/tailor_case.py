"""Portable sewing case for West Parcels. Local +Y is the hinge side.

The origin matches the upright case from earlier saves. Keep the feet
8.6 units below it. The satchel has a rigid bottom and a sprung lid.
The bottom, fingers and keeper loops must remain clear of the moving lid.
"""
from __future__ import annotations

import json
from math import sin, pi, radians
from pathlib import Path
import os
import struct
import subprocess

from foundry import AUTHOR, PARTS, author_cmd

ROOT = "models/city27/tailor_case"
FILES = [ROOT+k for k in (*PARTS, ".phy")] + ["materials/"+ROOT+k for k in (".vmt",".vtf","_normal.vtf")]
PREVIOUS = "models/props_c17/briefcase001a.mdl"
Z0, SEAM, HINGE = -8.6, 4.71, 6.66
LOCK, PIN, WIDTH, DEPTH = 6.55, 5.43, 10.4, 6.45
FPS, FRAMES = 30, 26
ITEM = "c27_alterations"
TAG = "ticket"
BONES = (("base",-1,(0,0,0)), ("cover",0,(0,HINGE,Z0+SEAM)),
         ("left",1,(-LOCK,-6.92-HINGE,PIN-SEAM)), ("right",1,(LOCK,-6.92-HINGE,PIN-SEAM)))
# A single atlas and one draw for the case. The little counterfoil
# belongs to a second, independently removable bodygroup.
PALETTE = {"hide":(105,57,41), "liner":(64,84,73), "binding":(66,32,24),
           "brass":(184,141,77), "black":(32,29,27), "piping":(146,82,44),
           "hem":(147,47,35), "chalk":(204,193,162), "stamp":(202,177,134),
           "lining":(54,66,60), "docket":(215,197,157), "lid":(105,57,41)}
PATCHES = {
    "lid":(10,10,1014,624), "hide":(40,70,918,552),
    "liner":(8,648,389,1016), "lining":(14,663,366,1002),
    "binding":(411,649,550,771), "brass":(574,649,749,770),
    "black":(770,649,837,771), "piping":(851,649,1014,771),
    "stamp":(407,790,664,937), "docket":(681,790,1014,1010),
    "hem":(413,954,515,1011), "chalk":(531,954,663,1011),
}


def phase(t, start, end):
    q = min(1.,max(0.,(t-start)/(end-start)))
    return q*q*(3.-2.*q)


def pose(frame, closing=False):
    # The straps release sequentially. The stop catches the lid just
    # past vertical and the check strap takes its weight.
    t = FRAMES-frame if closing else frame
    lift = phase(t,6,23)
    settle = 3.6 * sin(pi*phase(t,19,FRAMES))
    return (0.,radians(-103*lift-settle),radians(-87*phase(t,0,4)),
            radians(-87*phase(t,2,6)))


def skeleton(frames, closing=False):
    out = ["version 1","nodes"]
    for i,(name,parent,_) in enumerate(BONES):
        out.append(f'{i} "{name}" {parent}')
    out.extend(("end","skeleton"))
    for n,f in enumerate(frames):
        out.append(f"time {n}")
        for i,(_,_,(x,y,z)) in enumerate(BONES):
            angle = pose(f,closing)[i]
            out.append(f"{i} {x:.6f} {y:.6f} {z:.6f} {angle:.8f} 0 0")
    return "\n".join(out+["end",""])


def uv(which, u, v):
    x,y,r,b = PATCHES[which]
    if not -.0001 <= u <= 1.0001 or not -.0001 <= v <= 1.0001:
        raise ValueError((which,u,v))
    return ((x+(r-x)*u)/1024, (y+(b-y)*v)/1024)


def parcel_label(fabric):
    from PIL import ImageDraw
    from signshop import inscription, RED, CHARCOAL
    pen = ImageDraw.Draw(fabric)
    pen.rounded_rectangle((415,797,656,929),8,outline=RED,width=4)
    pen.line((420,848,650,848),fill=RED,width=2)
    inscription(fabric,(438,812,633,836),"WEST PARCELS",RED)
    inscription(fabric,(483,858,587,918),"114",CHARCOAL,family="courbd.ttf")
    inscription(fabric,(704,808,980,840),"ALTERATIONS",CHARCOAL)
    pen.line((696,855,997,855),fill=RED,width=3)
    for i in range(3):
        pen.line((698,894+38*i,993,894+38*i),fill=(91,107,110),width=2)
    inscription(fabric,(717,864,862,890),"2 COATS",CHARCOAL,family="cour.ttf")
    pen.ellipse((878,872,982,972),outline=RED,width=6)
    inscription(fabric,(895,906,965,940),"114",RED)


def cloth(palette=PALETTE, label=parcel_label):
    import numpy as np
    from PIL import Image
    rng = np.random.default_rng(270114)
    y,x = np.mgrid[:1024,:1024].astype(np.float32)
    def grain(n):
        grid = rng.normal(0,1,(n,n)).astype("float32")
        return np.asarray(Image.fromarray(grid).resize((1024,1024),Image.Resampling.BICUBIC))
    cells,noise = grain(275),grain(1024)
    raised = np.clip(.95-cells**2,0,1)
    grainmap = .042*noise + .084*cells + .11*grain(43) + .093*grain(14) + .064*grain(7)
    rgb = np.full((1024,1024,3),palette["hide"],np.float32)
    relief = np.zeros_like(x)
    rough = np.full_like(x,.16)
    for k,(a,t,r,b) in PATCHES.items():
        if k in ("hide","lining"):
            continue
        s = np.s_[max(0,t-6):b+7,max(0,a-6):r+7]
        rgb[s] = palette[k]
        if k == "lid":
            edge = np.minimum(np.minimum(x-a,r-x),np.minimum(y-t,b-y))
            wear = np.clip(1.-edge/39.+.5*grainmap,0,1)
            rgb[s] += wear[s][...,None]*[48,33,24]
            relief[s] = .26*raised[s]+.09*cells[s]+.23*grain(47)[s]
            rough[s] = np.clip(.21+.13*wear[s]+.09*cells[s],.05,.51)
            ix,iy = np.abs(x-512), np.abs(y-317)
            u,v = ix-445, iy-250
            rim = np.hypot(np.maximum(0,u),np.maximum(0,v))+np.minimum(0,np.maximum(u,v))
            along = np.where(u>v,iy,ix)
            seam = (abs(rim-29)<1.4)&(np.mod(along,12)<8)
            rgb[seam] = [184,126,81]
            relief[seam] += .46
            rgb[(rim>32)&(rim<35)] *= .59
        elif k == "liner":
            twill = (.62*np.sin(x*1.62+y*1.9)+.51*np.sin(y*1.54-x*2.12))[s]
            stripe = ((x[s]%52<3)|(y[s]%51<3))
            rgb[s] *= (1+.14*twill+.18*stripe)[...,None]
            relief[s] = .1*twill
        elif k == "brass":
            rough[s] = .67
            rgb[s] = np.clip(rgb[s]+np.minimum(0,cells[s]*2.7-22*grain(15)[s])[...,None],0,255)
            relief[s] = noise[s]*.039
    fabric = Image.fromarray(rgb.clip(0,255).astype('uint8'))
    label(fabric)
    rgb = np.asarray(fabric)*(1.+grainmap[...,None]*np.where(y[...,None]<633,1.,.61))
    dy,dx = np.gradient(relief)
    normals = np.stack((-dx,dy,np.ones_like(dx)),axis=2)
    normals /= np.linalg.norm(normals,axis=2,keepdims=True)
    base, normal = (np.full((1024,1024,4),255,np.uint8) for _ in range(2))
    base[:,:,:3] = np.clip(rgb,0,255)
    normal[:,:,:3] = 127.5*(normals+1)
    normal[:,:,3] = np.clip(255*rough,0,255)
    return base,normal


def studio_text(*, name="tailor_case", body="supply_"+ITEM, scale=1., extra="", lod=(238,561)):
    # 1004 is SCRIPT_EVENT_SOUND in scriptevent.h. It travels with the
    # sequence and fires on the server, at the catch, not when VGUI opens.
    factor = f"$scale {scale:g}\n" if scale != 1. else ""
    core = f"""$modelname "city27/{name}.mdl"
{factor}$origin 0 0 0 -90
$body "chassis" "case.smd"
$bodygroup "{body}"
{{
    blank
    studio "{TAG}.smd"
}}
$cdmaterials "models/city27"
$surfaceprop "wood"
$sequence "idle" "rest.smd" fps 1
$sequence "loot_open" "raise.smd" {{
    fps {FPS} fadein 0 fadeout 0
    {{ event 1004 1 "DoorHandles.Unlocked3" }}
}}
$sequence "loot_close" "lower.smd" {{
    fps {FPS} fadein 0 fadeout 0
    {{ event 1004 19 "DoorHandles.Locked1" }}
}}
"""
    core += extra
    for i,d in enumerate(lod,1):
        core += f'$lod {d}\n{{\n    replacemodel "case.smd" "case_{i}.smd"\n'
        # Leave the small ticket present at all LODs. Removing a model
        # from a blank/visible bodygroup breaks this branch's VTX builder.
        core += '}\n'
    return core + '$collisionmodel "base.smd"\n{\n    $mass 3\n}\n'


def build(work, game, bindir, env):
    bake(work, game, bindir, env, root=ROOT, script="case_work.py", qc_text=studio_text(),
         body="supply_"+ITEM, fabric=cloth)


def bake(work, game, bindir, env, *, root, script, qc_text, body, fabric, cycle=()):
    """Compile the shared hinged frame with its own material and contents."""
    name = Path(root).name
    from signshop import write_vtf
    work.mkdir(parents=True,exist_ok=True)
    material = game/("materials/"+root)
    material.parent.mkdir(parents=True,exist_ok=True)
    (game/root).parent.mkdir(parents=True,exist_ok=True)
    cmd = author_cmd(work, [])
    cmd[cmd.index(str(AUTHOR))] = str(Path(__file__).with_name(script).resolve())
    with (work/"blender.log").open("wb") as log:
        ret = subprocess.run(cmd, env=env, stdout=log, stderr=subprocess.STDOUT)
    if ret.returncode:
        raise RuntimeError((work/"blender.log").read_text(errors="replace")[-1540:])
    counts = json.loads((work/"cutlist.json").read_bytes())
    if not counts["case"] > counts["case_1"] > counts["case_2"] > 0:
        raise ValueError(f"Bad case LOD {counts}")
    print(name,counts,"triangles",flush=True)
    base, normal = fabric()
    write_vtf(str(material)+".vtf",base,0x10,False)
    write_vtf(str(material)+"_normal.vtf",normal,0x80,True)
    material.with_suffix(".vmt").write_text(
        '"VertexLitGeneric"\n{\n'
        f'    "$basetexture" "{root}"\n    "$bumpmap" "{root}_normal"\n'
        '    "$phong" "1"\n    "$phongexponent" "18"\n    "$phongboost" "0.6"\n'
        '    "$phongfresnelranges" "[.16 .48 .72]"\n    "$surfaceprop" "wood"\n}\n',
        encoding="ascii",newline="\n")
    for stem,frames,closing in (("rest",[0],False),("raise",range(FRAMES+1),False),
                                ("lower",range(FRAMES+1),True)):
        (work/(stem+".smd")).write_text(skeleton(frames,closing),encoding="ascii",newline="\n")
    if cycle:
        (work/"inspect.smd").write_text(skeleton(cycle),encoding="ascii",newline="\n")
    qc = work/(name+".qc")
    qc.write_text(qc_text,encoding="ascii",newline="\n")
    log = work/"studio.log"
    with log.open("wb") as dst:
        code = subprocess.run([str(bindir/"studiomdl.exe"),"-game",str(game),"-nop4",str(qc.resolve())],
                              env=env,cwd=work,stdout=dst,stderr=subprocess.STDOUT).returncode
    text = log.read_text(errors="replace")
    if code or "ERROR" in text or "WARNING" in text:
        raise RuntimeError(text[-1594:])
    checks = set()
    for ext,index in zip((*PARTS,".phy"),(8,8,16,12),strict=True):
        data = (game/(root+ext)).read_bytes()
        checks.add(struct.unpack_from("<I",data,index)[0])
        if ext == ".vvd":
            n,a,b,c = struct.unpack_from("<4i",data,12)
            if not n == 3 or not a>b>c>0:
                raise ValueError("Lost one of the case LODs")
        if ext == ".phy" and struct.unpack_from("<i",data,8)[0] != 1:
            raise ValueError("Missing tray collision")
        if ext == ".mdl" and any(k+b"\x00" not in data for k in (b"loot_open",b"loot_close",body.encode("ascii"))):
            raise ValueError("Sequence or counterfoil body group missing")
    if len(checks)!=1:
        raise ValueError("Case MDL/VVD/VTX/PHY mismatch")
