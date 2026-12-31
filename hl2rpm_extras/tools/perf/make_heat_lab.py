"""Eye-space heat/refraction and steam regression fixture. Never ship as a level.

Keep both banks identical in angular coordinates. The slats in front of
the refracting column should not move with the pattern behind it. Each
plume has a 3-second lifespan, regardless of distance or frame rate.
"""
import argparse
from pathlib import Path
import sys

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
from source_vmf import Level


def build():
    world = Level()
    world.courtyard(3072, 2752, 2240, "concrete/concretefloor005a")
    world.entity("info_player_start", (0, 0, 8), angles="0 0 0")
    world.entity("env_timecycle", (0, 0, 512), start_time=13, day_length_seconds=8640,
                 time_scale=0, targetname="lab_time")
    world.entity("env_cubemap", (0, 0, 576), cubemapsize=5)
    world.entity("env_fog_controller", (0, 24, 64), fogenable=1, fogstart=128,
                 fogend=5000, fogcolor="120 150 180", fogmaxdensity=1, spawnflags=1)
    for tag, sign, scale in (("near", -1, 1), ("far", 1, 4)):
        def pos(x, y, z):
            return sign * x * scale, sign * y * scale, 576 + z * scale

        def panel(x, y0, y1, z0, z1, texture, width=2):
            corners = tuple(zip(pos(x, y0, z0), pos(x + width, y1, z1)))
            world.box(tuple(map(min, corners)), tuple(map(max, corners)), texture, lightmap=32)

        dark, light = "dev/reflectivity_10", "dev/reflectivity_70"
        panel(656, -674, 674, -236, 360, dark, 8)
        # The spatial frequency of the bars exposes screen-copy or UV drift.
        # The horizontal cue crosses both dark and light parts of the card.
        for stripe in range(-20, 21):
            panel(648, 32*stripe, 32*stripe+16, -204, 318, light)
        panel(641, -650, 650, 68, 74, "dev/reflectivity_40")
        for y in (-315, 315):
            panel(448, y-4, y+4, -92, 60, "metal/metalwall001a", 6)
        # Left to right on screen: expanding and contracting heat columns,
        # then exactly the same pair using the normal shaded particle.
        for y, heat, first, last in (
                (360, 1, 18, 48), (120, 1, 48, 14),
                (-120, 0, 18, 48), (-360, 0, 48, 14)):
            world.entity("env_steam", pos(512, y, -64), angles="-90 0 0",
                         targetname=f"test_{tag}_{y}", InitialState=1, Type=heat,
                         StartSize=first*scale, EndSize=last*scale, RollSpeed=0,
                         JetLength=192*scale, Speed=64*scale, SpreadSpeed=0,
                         Rate=14, rendercolor="215 210 205", renderamt=218)
    return world


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("output", type=Path)
    build().write(parser.parse_args().output / "rpm_lab_heat.vmf")
