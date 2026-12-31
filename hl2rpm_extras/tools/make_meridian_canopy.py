"""Matching retractable metal and glass canopies between a pair of concrete bays."""
from pathlib import Path
import sys
from source_vmf import Level


def make(path, glass=False):
    level = Level('sky_day01_01')
    floor = "concrete/concretefloor005a"
    masonry = "brick/brickwall001a"
    steel = "metal/metalwall014a"
    panel = "glass/glasswindow007a" if glass else steel
    level.courtyard(832, 832, 768, floor)
    level.entity("info_player_start", (-410, 0, 16), angles="0 0 0")
    level.entity("env_cubemap", (-212, 0, 84), cubemapsize=6)
    level.box((490, -750, 0), (514, 750, 256), masonry)
    for y in (-640, 620):
        level.box((-690, y, 0), (490, y + 20, 216), masonry)
    # The panel travels 416 units from the central bay to the left.
    for x in (-144, 244):
        for y in (-196, 180, 576):
            level.box((x, y, 0), (x+12, y+16, 216), steel)
        level.box((x, -196, 210), (x+12, 592, 222), steel)
    level.box((-144, -602, 186), (256, -223, 205), steel)
    slab = level.brush((-144, -194, 180), (256, 194, 204), panel)
    level.entity("func_movelinear", children=[slab], targetname="canopy",
                 movedir="0 90 0", startposition=0, movedistance=416, speed=1450,
                 spawnflags=0, rendermode=0, renderamt=255, rendercolor="255 255 255")
    # A second, independent panel starts hidden and is enabled at rest.
    # Its appearance cannot be detected by following the current draw list.
    shade = level.brush((-144, 222, 272), (256, 610, 288), panel)
    level.entity("func_brush", children=[shade], targetname="shade",
                 StartDisabled=1, Solidity=0, rendermode=0, renderamt=255, rendercolor="255 255 255")
    level.write(path)


if __name__ == "__main__":
    directory = Path(sys.argv[1]) if len(sys.argv) > 1 else Path.cwd()
    directory.mkdir(parents=True, exist_ok=True)
    make(directory / "rpm_lab_canopy.vmf")
    make(directory / "rpm_lab_skylight.vmf", glass=True)
