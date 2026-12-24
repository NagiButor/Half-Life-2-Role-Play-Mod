"""Flat courtyard with raised strips, for checking drainage across edges."""
from pathlib import Path
import sys
from source_vmf import Level


def make(path):
    level = Level('sky_day01_01')
    concrete = 'concrete/concretefloor005a'
    level.courtyard(832, 832, 768, concrete)
    level.entity("info_player_start", (-460, 0, 24), angles="0 0 0")
    level.entity("env_cubemap", (-212, 0, 84), cubemapsize=6)
    for y in range(-360, 361, 72):
        level.box((-300, y-6, 0), (300, y+6, 8), concrete)
    level.write(path)


if __name__ == "__main__":
    directory = Path(sys.argv[1]) if len(sys.argv) > 1 else Path.cwd()
    directory.mkdir(parents=True, exist_ok=True)
    make(directory / 'rpm_lab_steps.vmf')
