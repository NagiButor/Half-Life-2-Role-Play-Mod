"""Paired Source air tests, kept out of the campaign.

From (0,0,192), the left panels are in the 3D sky and the right
panels in the street. Both are 1024 HU ahead. A second, deeper pair
is visible across the opposite end. The sky room has its own PVS.
"""
import argparse
from pathlib import Path
import sys

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
from source_vmf import Level


def build(scale):
    if scale not in (1, 16):
        raise ValueError("Expected a full size or sixteenth-scale camera")
    level = Level()
    level.courtyard(2432, 1408, 896, "concrete/concretefloor005a")
    level.entity("info_player_start", (0, 0, 8), angles="0 0 0")
    level.entity("env_timecycle", (0, 0, 364), start_time=13, day_length_seconds=8640,
                 time_scale=0, targetname="lab_time")
    level.entity("env_cubemap", (0, 0, 184), cubemapsize=5)
    level.entity("env_fog_controller", (36, 0, 128), fogenable=1, fogstart=128,
                 fogend=4800, fogcolor="115 144 176", fogmaxdensity=1, spawnflags=1)

    x = -8192
    level.entity("sky_camera", (x, 0, 0), scale=scale, fogenable=1, fogstart=128,
                 fogend=4800, fogcolor="115 144 176", fogmaxdensity=1)
    sky = "tools/toolsskybox"
    level.box((x-2448, -1424, -96), (x+2448, 1424, -80), sky)
    level.box((x-2448, -1424, 896), (x+2448, 1424, 912), sky)
    level.box((x-2448, -1424, -80), (x-2432, 1424, 896), sky)
    level.box((x+2432, -1424, -80), (x+2448, 1424, 896), sky)
    level.box((x-2432, -1424, -80), (x+2432, -1408, 896), sky)
    level.box((x-2432, 1408, -80), (x+2432, 1424, 896), sky)

    for origin, factor, sign in ((0, 1, -1), (x, scale, 1)):
        # Two constant-reflectance panels allow a contrast measurement
        # independent of exposure and arbitrary brush texture coordinates.
        for lo, hi, name in ((64, 304, "dev/reflectivity_20"), (304, 544, "dev/reflectivity_70")):
            y0, y1 = sorted((sign * lo // factor, sign * hi // factor))
            level.box((origin+1024//factor, y0, 0), (origin+1056//factor, y1, 512//factor), name)
            level.box((origin-2080//factor, y0*2, 0), (origin-2048//factor, y1*2, 704//factor), name)
        if factor == 1:
            # The same studio mesh and masked grille as the station.
            for kind, model, offset in (("prop_static", "woodwall030b_window02a", 600),
                                        ("prop_dynamic", "woodwall030b_window02a_bars", 596)):
                level.entity(kind, (origin+offset, sign*112, 264),
                             model=f"models/props_wasteland/{model}.mdl",
                             angles="0 90 0", solid=0, disableshadows=1)
    return level


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("output", type=Path)
    args = parser.parse_args()
    for size in (1, 16):
        build(size).write(args.output / f"rpm_lab_air{size}.vmf")
