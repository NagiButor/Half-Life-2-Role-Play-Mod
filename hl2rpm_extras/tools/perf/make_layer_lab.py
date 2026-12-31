"""Calibrated Source map for late-drawn materials. No campaign dependencies.

Eye at (0,0,576). The +X bank is four times farther and four times
larger than the -X bank. Keep the depth behind each bank independent
from the depth of the effect. Do not use these panels as game content.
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

        # A neutral backstop, an alpha-tested fence and a translucent pane.
        panel(656, -666, 666, -144, 382, "dev/reflectivity_20", 8)
        panel(512, -592, -384, 20, 176, "metal/metalfence004a")
        panel(512, 384, 592, 20, 176, "glass/glasswindowbreak070a")
        for j, tex in enumerate(("dev/reflectivity_10", "dev/reflectivity_70")):
            panel(512, -96 + 96*j, 96*j, 20, 176, tex, 4)

        # Both emitters cross a two-tone card. A plume in shade can
        # legitimately have exactly the same luminance as one surface.
        # Place the seam on the ray through the middle of each column.
        for c in (-284, 284):
            panel(646, c-72, c, -80, 210, "dev/reflectivity_10")
            panel(646, c, c+72, -80, 210, "dev/reflectivity_70")

        # The same stock additive beam has the same angular width in both banks.
        for end, y in (("a", -475), ("b", 475)):
            world.entity("info_target", pos(512, y, 216), targetname=f"{tag}_{end}")
        world.entity("env_beam", pos(512, 0, 216), targetname="beam_" + tag,
                     LightningStart=tag + "_a", LightningEnd=tag + "_b",
                     texture="sprites/laserbeam.vmt", life=0, BoltWidth=10*scale,
                     TextureScroll=0, NoiseAmplitude=0, rendercolor="165 100 30",
                     renderamt=168, spawnflags=1, damage=0, HDRColorScale=0.7)
        world.entity("env_sprite", pos(512, 0, 282), targetname="spot_" + tag,
                     model="sprites/light_glow02_add.vmt", scale=scale*0.65, rendermode=5,
                     rendercolor="60 160 240", renderamt=190, spawnflags=1,
                     HDRColorScale=0.7, framerate=0)

        # Steam goes through the CPU particle manager in eye space. The other
        # emitter uses the directional smoke material. Compare both with the
        # bank's own unlit background rather than comparing plume shapes.
        for cls, y in (("env_steam", 225), ("env_smokestack", -225)):
            more = dict(Type=0, RollSpeed=0) if y > 0 else dict(
                BaseSpread=6*scale, Twist=0, Roll=0, WindAngle=0, WindSpeed=0,
                SmokeMaterial="particle/smokestack.vmt")
            # C_SteamJet uses local forward, C_SmokeStack local up.
            angles = "-90 0 0" if cls == "env_steam" else "0 0 0"
            world.entity(cls, pos(512, y, -46), targetname=f"plume_{tag}_{cls}",
                         InitialState=1, angles=angles, StartSize=32*scale, EndSize=50*scale,
                         JetLength=192*scale, SpreadSpeed=2*scale, Speed=110*scale,
                         Rate=32, rendercolor="240 230 215", renderamt=230, **more)
    # One stock PCF with depth blending, independent sky behind it.
    world.entity("info_particle_system", (0, 2120, 520), angles="0 0 0",
                 targetname="pcf", effect_name="Skybox_Smoke_01", start_active=1)
    return world


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("output", type=Path)
    build().write(parser.parse_args().output / "rpm_lab_layers.vmf")
