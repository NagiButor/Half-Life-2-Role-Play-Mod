"""Displacement surfaces composed of mounted HL2 and EP2 textures.

In Valve's blendgrassgravel002b the detail type seeds shrubs *on* the
secondary gravel texture. The worn truck lane is swept between shifts.
A separate VMT keeps the correct footstep surface, cuts detail draws
on the lane and leaves the stock material untouched.
"""
from __future__ import annotations

from pathlib import Path
from math import atan2, cos, degrees, radians, sin


SLAG = "city27/land/cinder_track"
CUTTING = "city27/land/shale"
SCREENINGS = "city27/land/screenings"
WRAPPERS = {
    SCREENINGS: ('"WorldVertexTransition"\n{\n'
                 '    "$basetexture" "nature/forest_grass_01"\n'
                 '    "$basetexture2" "nature/gravelfloor004a"\n'
                 '    "$surfaceprop" "grass"\n'
                 '    "$surfaceprop2" "gravel"\n'
                 '    "$blendmodulatetexture" "nature/blendtexture01"\n'
                 '    "%tooltexture" "nature/gravelfloor004a"\n'
                 '}\n'),
    CUTTING: ('"WorldVertexTransition"\n{\n'
              '    "$basetexture" "nature/forest_grass_01"\n'
              '    "$basetexture2" "nature/forest_rock_01"\n'
              '    "$surfaceprop" "grass"\n'
              '    "$surfaceprop2" "rock"\n'
              '    "$blendmodulatetexture" "nature/blendtexture01"\n'
              '    "%tooltexture" "nature/forest_rock_01"\n'
              '}\n'),
    SLAG: ('"WorldVertexTransition"\n{\n'
           '    "$basetexture" "nature/forest_grass_01"\n'
           '    "$basetexture2" "nature/gravelfloor002a"\n'
           '    "$surfaceprop" "grass"\n'
           '    "$surfaceprop2" "gravel"\n'
           '    "%tooltexture" "nature/blendgrassgravel001a_tooltexture"\n'
           '}\n'),
}


def surfaces(report):
    return {f"materials/{k}.vmt": WRAPPERS[k] for k in report["materials"]
            if k.startswith("city27/land/")}


def install(report, game):
    for rel, text in surfaces(report).items():
        dst = Path(game)/rel
        dst.parent.mkdir(exist_ok=True, parents=True)
        if not dst.exists() or dst.read_bytes() != text.encode("ascii"):
            dst.write_bytes(text.encode("ascii"))


def stock(m, land, model, x, y, yaw=0, bury=0, width=0, *, distance=0, solid=6, **kwargs):
    """Bury the whole root of a tree, not the centre of the tree.

    Four extra samples cover the lower side on an inclined bank. Optional
    fade values begin beyond playable cover. Foliage with an actual trunk
    retains its studio collision and is never faded close to the player.
    """
    z = land.height(x, y)
    if width:
        for dx, dy in ((width, 0), (-width, 0), (0, width), (0, -width)):
            z = min(z, land.height(x+dx, y+dy))
    if distance:
        kwargs.update(fademindist=distance, fademaxdist=round(distance*1.21))
    m.prop(model, (x, y, round(z-bury, 2)), yaw, solid=solid, **kwargs)


TREES = {
    # short tag -> model name, root radius, insertion depth, fade start
    "pop": ("tree_poplar_01", 30, 8, 8050),
    "old": ("tree_deciduous_02a", 58, 5, 6300),
    "lime": ("tree_deciduous_01a", 16, 5, 5900),
    "pear": ("tree_deciduous_03a", 14, 5, 4350),
    "snag": ("tree_dead03", 22, 6, 5000),
    "dry": ("tree_dead02", 24, 7, 5200),
    "spruce": ("tree_pine04", 24, 7, 5400),
    "fir": ("tree_pine05", 22, 8, 5860),
    "cedar": ("tree_pine06", 27, 9, 5400),
    "sapling": ("tree_pine_03", 17, 4, 3150),
    "tower": ("tree_pine_large", 29, 7, 6940),
}

LEAVES = {
    "hazel": ("shrub_01a", 8, 1980),
    "rose": ("shrub_small", 5, 1500),
    "shrub": ("bush2", 3, 1330),
    "reed": ("cattails", 9, 2130),
    "fern": ("ferns02", 2, 970),
    "bracken": ("ferns03", 2, 980),
    "tuft": ("grass_cluster01a", 1, 1190),
    "sedge": ("grass_cluster02a", 3, 1390),
}


def plant(m, land, kind, *locations):
    if kind in TREES:
        model, width, bury, fade = TREES[kind]
        solid = 6
    else:
        model, bury, fade = LEAVES[kind]
        width, solid = 0, 0
    for x, y, yaw in locations:
        stock(m, land, "props_foliage/"+model, x, y, yaw, bury, width,
              distance=fade, solid=solid)


def split_rail(m, land, start, lengths):
    """Follow an exposed footpath with connected EP2 split rails.

    Given a heading and span in HU, solve the projected length on this
    slope. Positive rotation about local X lifts the north (+Y) end.
    """
    x, y = start
    z = land.height(x, y)
    for heading, length in lengths:
        assert length in (128, 256, 512)
        vx, vy = cos(radians(heading)), sin(radians(heading))
        run = length
        for _ in range(5):
            a, b = x+vx*run, y+vy*run
            h = land.height(a, b)
            if abs(h-z) >= length:
                raise ValueError("Upright span at edge of a bank")
            run = (length**2-(h-z)**2)**.5
        h0 = land.height((x+a)/2, (y+b)/2)
        offset = max(2, (z+h)/2-h0+1)
        if offset > 13 or abs(h-z) > .38*length:
            raise ValueError(f"Start a shorter rail at {(round(x), round(y))}")
        m.prop("props_forest/fence_trail_"+str(length),
               (round((x+a)/2, 2), round((y+b)/2, 2), round((z+h)/2-offset, 2)),
               angles=(0, heading-90, round(degrees(atan2(h-z, run)), 3)),
               fademindist=3120, fademaxdist=3950)
        x, y, z = a, b, h
