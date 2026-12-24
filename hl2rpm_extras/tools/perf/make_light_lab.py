"""Generate paired lighting fixtures. The open threshold separates wet and dry ground."""
import argparse
from pathlib import Path
import sys

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
from source_vmf import Level


def build(dynamic):
    m = Level()
    concrete = "concrete/concretefloor005a"
    wall = "brick/brickwall001a"
    metal = "metal/metalwall004a"
    plaster = "plaster/plasterwall003a"
    m.courtyard(1280, 896, 896, concrete)
    m.entity("info_player_start", (-456, -168, 8), angles="0 2 0")
    # Garage with one open bay facing the courtyard and a shadow caster
    # across the line of sight to each wall lamp.
    m.box((-624, -400, 0), (624, -384, 224), plaster, 8)
    m.box((-624, -384, 0), (-608, 320, 224), wall)
    m.box((608, -384, 0), (624, 320, 224), wall)
    m.box((-608, 304, 0), (-256, 320, 224), plaster, 8)
    m.box((256, 304, 0), (608, 320, 224), plaster, 8)
    m.box((-256, 304, 176), (256, 320, 224), metal)
    m.box((-640, -416, 224), (640, 336, 240), concrete)
    for x in (-192, 192):
        m.box((x-12, -100, 0), (x+12, -76, 224), metal)
        m.box((x-16, -104, 0), (x+16, -72, 14), concrete)
    for x in (-416, -96, 96, 416):
        m.box((x-28, -334, 0), (x+28, -278, 60), "wood/woodfloor001a")
    for x in (-448, 0, 448):
        m.entity("env_cubemap", (x, 0, 96), cubemapsize=5)
    m.entity("env_cubemap", (0, 568, 96), cubemapsize=5)
    if dynamic:
        m.entity("light_deferred_global", (0, 0, 450), angles="48 135 0", spawnflags=3,
                 diffuse="248 223 186 440", ambient_high="133 158 193 75", ambient_low="80 69 62 58")
    m.entity("env_timecycle", (0, 0, 380), start_time=12, day_length_seconds=8640,
             time_scale=0, targetname="lab_time")
    def lamp(name, xyz, rgb, spot=False, timed=False):
        kv = dict(targetname=name) if name else {}
        if timed:
            kv.update(enable_from_hour=20, enable_to_hour=6, time_toggle_shadows=1)
        m.box((xyz[0]-12, xyz[1]-12, 207), (xyz[0]+12, xyz[1]+12, 224), metal)
        if dynamic:
            m.entity("light_deferred", xyz, angles="90 0 0", light_type=int(spot), diffuse=rgb,
                     ambient="0 0 0 0", radius=416, power=2, spawnflags=3,
                     spot_cone_inner=60, spot_cone_outer=97, autoshadow=0, **kv)
        else:
            extra = dict(angles="0 0 0", pitch=-90, _cone=48, _inner_cone=30) if spot else {}
            m.entity("light_spot" if spot else "light", xyz, _light=rgb, _lightHDR="-1 -1 -1 1",
                     _lightscaleHDR=1, _quadratic_attn=1, _linear_attn=0,
                     _constant_attn=0, **extra, **kv)
    lamp("lab_warm", (-320, -225, 171), "255 144 61 470")
    lamp("lab_cold", (320, -225, 171), "91 179 255 540", True)
    lamp("", (-438, 126, 174), "212 242 218 210")
    lamp("lab_night", (438, 126, 174), "255 104 54 380", True, True)
    return m


def build_pool():
    """Mirror two switchable lights, even when the wall is off screen."""
    m = Level("sky_day02_03")
    concrete = "concrete/concretefloor005a"
    white = "plaster/plasterwall003a"
    metal = "metal/metalwall004a"
    m.courtyard(920, 960, 800, concrete)
    m.box((-920, -960, 0), (920, -584, 108), concrete)
    m.box((-920, 376, 0), (920, 960, 108), concrete)
    m.box((-920, -584, 0), (920, 376, 96),
          ("nature/water_coast01",) + ("tools/toolsnodraw",) * 5)
    m.box((-880, 408, 108), (880, 440, 544), white, 8)
    for x in (-864, 0, 864):
        m.box((x-10, 388, 108), (x+10, 408, 544), metal)
    m.entity("info_player_start", (0, -704, 114), angles="0 90 0")
    m.entity("water_lod_control", (256, -760, 172), cheapwaterstartdistance=4096,
             cheapwaterenddistance=8192)
    for x in (-512, 512):
        m.entity("env_cubemap", (x, -524, 196), cubemapsize=5)
    m.entity("light_deferred_global", (0, 0, 600), angles="48 135 0", spawnflags=3,
             diffuse="248 223 186 440", ambient_high="133 158 193 75", ambient_low="80 69 62 58")
    m.entity("env_timecycle", (0, 0, 380), start_time=23, day_length_seconds=8640,
             time_scale=0, targetname="lab_time")
    for name, x, rgb, spot in (("lab_warm", 332, "255 82 23 660", False),
                               ("lab_cold", -332, "32 153 255 780", True)):
        m.entity("light_deferred", (x, 254, 314), angles="0 90 0", light_type=int(spot),
                 diffuse=rgb, ambient="0 0 0 0", radius=384, power=2, spawnflags=3,
                 spot_cone_inner=72, spot_cone_outer=110, autoshadow=0, targetname=name)
    return m


if __name__ == "__main__":
    parser = argparse.ArgumentParser()
    parser.add_argument("output", type=Path)
    parser.add_argument("--pool", action="store_true", help="Also emit the water and reflection test map")
    args = parser.parse_args()
    if args.pool:
        build_pool().write(args.output / "rpm_lab_pool.vmf")
    for flag, variant in [(True, "dynamic"), (False, "vrad")]:
        build(flag).write(args.output / f"rpm_lab_{variant}.vmf")
