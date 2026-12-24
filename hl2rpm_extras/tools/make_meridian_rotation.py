"""Two equal test cells at different distances from the BSP origin."""
from pathlib import Path
import sys

from source_vmf import Level


def make(path):
    level = Level('sky_day01_01')
    concrete = 'concrete/concretefloor005a'
    for x, y in ((0, 0), (12288, -11264)):
        def block(a, b, top=False):
            low = (a[0] + x, a[1] + y, a[2])
            high = (b[0] + x, b[1] + y, b[2])
            level.box(low, high, 'tools/toolsskybox' if top else concrete)

        block((-272, -272, -16), (272, 272, 0))
        block((-272, -272, 256), (272, 272, 272), True)
        block((-272, -272, 0), (-256, 272, 256))
        block((256, -272, 0), (272, 272, 256))
        block((-256, -272, 0), (256, -256, 256))
        block((-256, 256, 0), (256, 272, 256))
        level.entity("env_cubemap", (x, y, 128), cubemapsize=6)
        level.entity("light", (x, y, 160), _light='255 255 255 90')
    level.entity("light_environment", (0, 0, 192), angles="0 135 0", pitch=-48,
                 _light="248 223 186 500", _ambient="162 183 219 92")
    level.entity("info_player_start", (-80, 0, 24), angles="0 0 0")
    level.write(path)


if __name__ == "__main__":
    directory = Path(sys.argv[1]) if len(sys.argv) > 1 else Path.cwd()
    directory.mkdir(parents=True, exist_ok=True)
    make(directory / 'rpm_lab_rotation.vmf')
