"""A gravity-fed stream between a fixed nozzle and a drain, in Source units.

The same 11 cross sections are skinned at every LOD. Animate the leading
and trailing edge of the pour, so stopping the handle lets the last bit
of water reach the grate. The nozzle and drain stay fixed.
"""
from math import ceil, cos, sin, sqrt, pi

LENGTH, SPEED, GRAVITY = 27.61, 62., 514.
FPS, OPEN_TIME = 30, 1.43
RINGS = 11


def travelled(t):
    t = max(0.,t)
    return min(LENGTH,t*(SPEED+GRAVITY*.5*t))


def speed(depth):
    return sqrt(SPEED**2 + 2*GRAVITY*depth)


def section(i):
    return LENGTH*i/(RINGS-1)


def frame(i,t):
    depth = section(i)
    if t is None:
        return 0.,0.,-depth
    start,end = travelled(t-OPEN_TIME),travelled(t)
    # When the water column breaks, keep the thin terminal cross
    # sections in order, slightly recessed into the nozzle or drain.
    at = start+(end-start)*depth/LENGTH
    phase = 2*pi*(5.7*t-1.8*at/LENGTH)
    k = (end-start)/LENGTH*(at/LENGTH)**1.25
    return .17*k*sin(phase),.11*k*cos(phase*.74),-at


def skeleton(times):
    nodes = ['version 1','nodes','0 "root" -1']
    nodes.extend(f'{i+1} "water_{i:02d}" 0' for i in range(RINGS))
    nodes.extend(['end','skeleton'])
    for f,t in enumerate(times):
        nodes.extend((f"time {f}", "0 0 0 0 0 0 0"))
        for i in range(RINGS):
            x,y,z = frame(i,t)
            nodes.append(f"{i+1} {x:.6f} {y:.6f} {z:.6f} 0 0 0")
    return "\n".join([*nodes,"end",""])


def rig(folder, root):
    # Blender authored the rings in bind pose. Assign the whole rim
    # to one bone and keep the exported normal and UV at every seam.
    for suffix in ("","_1","_2"):
        src = folder/(root+suffix+".smd")
        _,tris = src.read_text(encoding="ascii").split("triangles\n")
        records, seen = [],set()
        for record in tris.splitlines():
            fields = record.split()
            if len(fields)==9:
                depth = -float(fields[3])
                index = round(depth/section(1))
                if not 0 <= index < RINGS or abs(section(index)-depth) > .0001:
                    raise ValueError(f"Off-section vertex for {root} at {depth}")
                fields[0] = str(index+1)
                record = " ".join(fields)
                seen.add(index)
            records.append(record)
        if len(seen) != RINGS:
            raise ValueError(f"Lost rim in {src.name}")
        src.write_text(skeleton([None])+"triangles\n"+"\n".join(records)+"\n",
                       encoding="ascii",newline="\n")
    (folder/"closed.smd").write_text(skeleton([0.]),encoding="ascii",newline="\n")
    fall_time = 2*LENGTH/(speed(LENGTH)+SPEED)
    last = ceil((OPEN_TIME+fall_time)*FPS)
    (folder/"pour.smd").write_text(skeleton([j/FPS for j in range(last+1)]),
                                  encoding="ascii",newline="\n")
    return ('', '$sequence "idle" "closed.smd" fps 1\n'
            f'$sequence "pour" "pour.smd" fps {FPS} fadein 0 fadeout 0\n')
