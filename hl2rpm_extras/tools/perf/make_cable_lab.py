"""Cable material tests. Keep out of campaign builds.

The same four materials face the camera at 176 HU and 1408 HU.
A panel covers only half their length. Keep its depth far enough
behind the ropes for a wrong depth sample to show up in dense fog.
"""
import argparse
from pathlib import Path
import sys

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
from source_vmf import Level


def build():
    level = Level()
    level.courtyard(2304, 1120, 1152, "concrete/concretefloor005a")
    level.entity("info_player_start", (0, 0, 8), angles="0 0 0")
    level.entity("env_cubemap", (0, 0, 384), cubemapsize=5)
    level.entity("env_timecycle", (0, 0, 320), start_time=13, day_length_seconds=8640,
                 time_scale=0, targetname="lab_time")
    level.entity("env_fog_controller", (0, 24, 64), fogenable=1, fogstart=192,
                 fogend=3000, fogcolor="140 150 160", fogmaxdensity=1, spawnflags=1)
    for side, distance, span, label in ((1, 176, 240, "near"), (-1, 1408, 980, "far")):
        p = side * (distance+552)
        level.box((min(p, p+8*side), min(0, 1104*side), 48),
                  (max(p, p+8*side), max(0, 1104*side), 1096), "dev/reflectivity_50", lightmap=32)
        for i, (texture, width) in enumerate((
                ("chain", 14), ("cable", 3), ("cable_lit", 6), ("rope", 9))):
            key = f"{label}_{texture}"
            z = 404 + (1.5-i) * (42 if side > 0 else 100)
            props = dict(Width=width, Slack=0, TextureScale=1, Subdiv=2, Collide=0,
                         PositionInterpolator=2, RopeMaterial="cable/" + texture + ".vmt")
            level.entity("move_rope", (distance*side, -span, z), targetname=key,
                         NextKey=key+"_end", **props)
            level.entity("keyframe_rope", (distance*side, span, z), targetname=key+"_end", **props)
    return level


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("output", type=Path)
    build().write(parser.parse_args().output / "rpm_lab_cable.vmf")
