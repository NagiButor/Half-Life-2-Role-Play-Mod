"""Controlled sight lines to one courtyard through air, glass, and brick."""
from pathlib import Path
import sys
from source_vmf import Level


def make(path):
    level = Level('sky_day01_01')
    masonry = "brick/brickwall001a"
    level.courtyard(896, 896, 768, "concrete/concretefloor005a")
    level.entity("info_player_start", (192, 0, 16), angles="0 180 0")
    level.entity("env_cubemap", (96, 0, 84), cubemapsize=6)
    level.box((612, -846, 0), (640, 846, 432), masonry)
    for y in (-512, 0, 512):
        level.box((-504, y-192, 200), (0, y+192, 224), masonry)
        level.box((-504, y-192, 0), (-488, y+192, 200), masonry)
        for side in (-192, 176):
            level.box((-488, y+side, 0), (0, y+side+16, 200), masonry)
        for side in (-176, 64):
            level.box((-16, y+side, 0), (0, y+side+112, 200), masonry)
        level.box((-16, y-64, 0), (0, y+64, 32), masonry)
        level.box((-16, y-64, 156), (0, y+64, 200), masonry)
        if y == 0:
            level.box((-10, y-64, 32), (-6, y+64, 156), "glass/glasswindow007a")
        elif y > 0:
            level.box((-16, y-64, 32), (0, y+64, 156), masonry)
        level.entity("light", (-244, y, 162), _light="205 184 152 110")
    level.write(path)


if __name__ == "__main__":
    directory = Path(sys.argv[1]) if len(sys.argv) > 1 else Path.cwd()
    make(directory / "rpm_lab_awning.vmf")
