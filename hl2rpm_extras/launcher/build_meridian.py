#!/usr/bin/env python3
"""Build an x64 Meridian package under a NEW directory. Never install it implicitly."""
from __future__ import annotations

import argparse
import json
import os
from pathlib import Path
import re
import shutil
import stat
import subprocess
import sys
import tempfile

from meridian_deploy import DLLS, FIXED, atomic_copy, check64, digest, safe_path

EXTRAS = Path(__file__).resolve().parents[1]
SOURCE = EXTRAS.parent
SHADERS = SOURCE / "materialsystem/stdshaders"
PROTOBUF_LIB = Path("thirdparty/protobuf-2.6.1/bin/win64/2015/staticcrt/release/libprotobuf.lib")
# Official ValveSoftware/source-sdk-2013, revision 20709ee115380dea9bdab5da70243262d25ae1dd.
PROTOBUF_SHA256 = "62d4b3a48ef4694caee47c3c490d6a21c3ba7a23b7b2a9ba370ad054a9323006"
sys.path.insert(0, str(EXTRAS / "tools/perf"))
from meridian import check_fpgi, find_map, mount_game

# These are shader *sources*. Some SDK filenames differ from both their
# compiler target and the .inc/.vcs names (especially water and procedural sky).
PROGRAMS = """
SDK_water_ps2x SDK_WaterCheap_ps2x SDK_Water_vs20 SDK_WaterCheap_vs20
composite_ps30 deferred_eyes_gbuffer_ps30 deferred_eyes_gbuffer_vs30 deferred_glass_ps30
debug_lighting_ctrl_ps30 deferred_skyvis_ps30 deferred_ssao_ps30 deferred_ssgi_ps30 gaussianblur_6_ps30
gbuffer_defshading_ps30 gbuffer_vs30 hl2rpm_depthalpha_ps30 hl2rpm_fxaa_ps30
hl2rpm_lum_ps30 hl2rpm_bloom_ps30 hl2rpm_mirror_ps30 hl2rpm_postfx_ps30 hl2rpm_sky_ibl_ps30 hl2rpm_taa_ps30 hl2rpm_unlitfx_ps30
lightingpass_global_ps30 lightingpass_point_ps30 lightingpass_spot_ps30
meridian_probe_mix_ps30 meridian_reflect_table_ps30 meridian_refraction_ps30
meridian_ground_vs30 meridian_ground_ps30 meridian_facade_ps30
meridian_fade_vs30 meridian_fade_ps30 meridian_window_ps30 meridian_field_ps30
meridian_cable_vs30 meridian_cable_ps30 hl2rpm_sprite_ps30
meridian_smokecard_vs30 meridian_smokecard_ps30 meridian_particle_air_ps30
meridian_dual_vs30 meridian_dual_ps30 meridian_shell_vs30 meridian_shell_ps30
procsky_atmo_ps20b procsky_atmo_vs20 shadowpass_vs30 volumpass_sun_ps30 meridian_shaft_ps30
weather_cloudresolve_ps30 weather_clouds_ps30 weather_post_ps30
weather_rain_ps30 weather_rain_vs30 meridian_raindrop_ps30 weather_wet_gbuf_ps30
""".split()


def target(source: str) -> tuple[str, str]:
    if source.lower().startswith("sdk_water"):
        return "20b", source.replace("_ps2x", "_ps20b")
    return "30", source.replace("_ps20b", "_ps30").replace("_vs20", "_vs30")


def msbuild(exe: Path | None) -> Path:
    if exe:
        return exe.resolve(strict=True)
    if found := shutil.which("MSBuild.exe"):
        return Path(found)
    locator = Path(os.environ.get("ProgramFiles(x86)", "C:/Program Files (x86)"))
    locator /= "Microsoft Visual Studio/Installer/vswhere.exe"
    if locator.is_file():
        proc = subprocess.run([str(locator), "-latest", "-products", "*", "-requires",
                               "Microsoft.Component.MSBuild", "-find", r"MSBuild\**\Bin\amd64\MSBuild.exe",
                               "-utf8"], capture_output=True, check=True, encoding="utf-8-sig")
        for p in proc.stdout.splitlines():
            if Path(p).is_file():
                return Path(p)
    raise FileNotFoundError("Run in a Visual Studio developer shell or pass --msbuild")


def ensure_protobuf(sdk_src: Path | None):
    """The VPC projects link an SDK library under an ignored Release directory."""
    dst = SOURCE / PROTOBUF_LIB
    if dst.is_file():
        with dst.open("rb") as lib:
            if lib.read(8) != b"!<arch>\n":
                raise ValueError(f"Invalid existing SDK library: {dst}")
        return  # Respect existing source builds of protobuf.
    if not sdk_src or not (sdk_src / PROTOBUF_LIB).is_file():
        raise FileNotFoundError(f"Missing {dst}. Supply --sdk-src <source-sdk-2013/src> "
                                "from ValveSoftware/source-sdk-2013.")
    src = sdk_src / PROTOBUF_LIB
    if digest(src) != PROTOBUF_SHA256:
        raise ValueError(f"Unexpected SDK protobuf library: {src}. See MERIDIAN.md for the tested SDK revision.")
    atomic_copy(src, dst, PROTOBUF_SHA256)


def run_logged(args: list, cwd: Path, log: Path):
    print(f"{log.stem} -> {log}", flush=True)
    with log.open("wb") as output:
        result = subprocess.run([str(a) for a in args], cwd=cwd, stdout=output, stderr=subprocess.STDOUT)
    if result.returncode:
        raise RuntimeError(f"Exit {result.returncode}. See {log}")


def validate_shader_files(names: list[str], root: Path = SHADERS):
    for name in names:
        _, binary = target(name)
        for p in (root / f"shaders/fxc/{binary}.vcs", root / f"include/{binary}.inc"):
            if not p.is_file() or p.stat().st_size < 16:
                raise ValueError(f"Missing or incomplete shader output {p}")


def compile_shaders(names: list[str], threads: int, logs: Path):
    # ShaderCompile may truncate output even on failure. Protect the previously
    # working outputs as a set, before invoking the first compilation.
    compiler = SOURCE / "game/ShaderCompile235/bin/ShaderCompile.exe"
    with tempfile.TemporaryDirectory(prefix="meridian_fxc_") as tmp:
        old = {}
        for name in names:
            if name not in PROGRAMS or not (SHADERS / (name + ".fxc")).is_file():
                raise ValueError(f"No shader source for {name}")
            _, binary = target(name)
            for p in (SHADERS / f"shaders/fxc/{binary}.vcs", SHADERS / f"include/{binary}.inc"):
                if p.is_symlink():
                    raise ValueError(f"Not a regular shader file: {p}")
                old[p] = Path(shutil.copy2(p, Path(tmp) / p.name)) if p.exists() else None
        try:
            for name in names:
                profile, binary = target(name)
                out = SHADERS / f"shaders/fxc/{binary}.vcs"
                stamp = out.stat().st_mtime_ns if out.exists() else -1
                # The SDK CRC cache may skip a program when only
                # its includes have changed. Require fresh bytecode.
                run_logged([compiler, "-force", "-threads", threads, "-ver", profile, "-shaderpath", ".",
                            name + ".fxc"], SHADERS, logs / (name + ".log"))
                validate_shader_files([name])
                if stamp == out.stat().st_mtime_ns:
                    raise RuntimeError("Compiler did not regenerate " + out.name)
        except BaseException:
            for p, before in old.items():
                if before and p.is_file() and digest(p) == digest(before):
                    continue
                # ShaderCompile marks its generated .inc files read-only.
                if p.is_file() and not (p.stat().st_mode & stat.S_IWRITE):
                    p.chmod(p.stat().st_mode | stat.S_IWRITE)
                if before is not None:
                    atomic_copy(before, p, digest(before))
                else:
                    p.unlink(missing_ok=True)
            raise


def projects():
    yield ("game_shader_dx9", SHADERS / "game_shader_dx9_episodic.vcxproj",
           SHADERS / "Release_dx9_mod_episodic_x64")
    for name in ("client", "server"):
        root = SOURCE / "game" / name
        yield name, root / f"{name}_episodic.vcxproj", root / "Release_mod_episodic_x64"


def build(out: Path, compiler: Path, jobs: int):
    for name, project, _ in projects():
        run_logged([compiler, project, f"/m:{jobs}", f"/p:CL_MPCount={jobs}", "/t:Build", "/p:Configuration=Release",
                    "/p:Platform=x64", "/p:PostBuildEventUseInBuild=false", "/v:minimal",
                    "/nologo", "/nodeReuse:false"], SOURCE, out / (name + ".log"))


def prepare_assets(assets: Path, mod: Path | None, demo: bool, gi: list[str]) -> dict[str, Path]:
    result = {}
    if demo:
        for side in ("station", "plaza"):
            name = f"maps/rpm_gate_{side}.bsp"
            result[name] = (assets / name).resolve(strict=True)
    if gi:
        mounts = mount_game(mod) if mod else ""
        for m in gi:
            if not re.fullmatch(r"[A-Za-z0-9_-]+", m):
                raise ValueError("Specify GI map names without paths")
            name = f"maps/fpgi/{m}.fpgi"
            cache = assets / name
            world = result.get(f"maps/{m}.bsp")
            if not world:
                # Validate against the user's mounted BSP. A different
                # version might be left over in the working directory.
                if not mod:
                    raise ValueError(f"Need --mod to locate {m}.bsp")
                world = find_map(m, mod, mounts)
            check_fpgi(cache, world)
            result[name] = cache
    return result


def package(out: Path, runtime: dict[str, Path]):
    # files.json is the commit point. A partial output tree cannot be installed.
    bins = {name: root for name, _, root in projects()}
    if set(DLLS) != set(bins):
        raise RuntimeError("Manifest and build targets differ")
    assets = dict(runtime)
    for name in sorted(FIXED):
        p = Path(name)
        if name.startswith("bin/"):
            assets[name] = bins[p.stem] / p.name
        elif name.startswith("cfg/"):
            assets[name] = EXTRAS / "tools/perf" / p.name
        elif name.endswith(".bat"):
            assets[name] = EXTRAS / "launcher" / p.name
        else:
            assets[name] = EXTRAS / p
    for v in sorted((SHADERS / "shaders/fxc").glob("*.vcs")):
        assets[f"shaders/fxc/{v.name}"] = v
    validate_shader_files(PROGRAMS)
    files = {}
    for key, src in assets.items():
        dst = safe_path(out, key)
        if src.stat().st_size < 16:
            raise ValueError(f"Incomplete input {src}")
        if src.suffix.lower() == ".dll":
            check64(src)
            if b"hl2rpm_local_gamepad" in src.read_bytes():
                raise RuntimeError(f"Test-only input hook in {src}")
        files[key] = digest(src)
        atomic_copy(src, dst, files[key])
    (out / "files.json").write_text(json.dumps(files, indent=2, sort_keys=True), encoding="utf-8")
    print(f"Ready: {len(files)} files in {out}")


def main():
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument("--out", type=Path, required=True, help="New directory for the package")
    ap.add_argument("--msbuild", type=Path, help="Path to MSBuild.exe")
    ap.add_argument("--sdk-src", type=Path,
                    help="Import missing x64 Release protobuf from a local Valve Source SDK 2013 src tree")
    ap.add_argument("--jobs", type=int, default=3, choices=range(1, 33), metavar="1..32")
    ap.add_argument("--recompile-shaders", action="store_true",
                    help="Regenerate the Meridian .vcs and .inc files with ShaderCompile235")
    ap.add_argument("--package-only", action="store_true", help="Use existing Release x64 builds")
    ap.add_argument("--assets", type=Path, help="Staging tree containing maps/ and maps/fpgi/")
    ap.add_argument("--mod", type=Path, help="Installed mod to locate the original BSPs")
    ap.add_argument("--demo", action="store_true", help="Include the two compiled rpm_gate maps")
    ap.add_argument("--gi", nargs="+", default=[], help="Include the specified GI caches")
    opts = ap.parse_args()
    if opts.package_only and opts.recompile_shaders:
        ap.error("Rebuild the DLLs after compiling shaders")
    if (opts.demo or opts.gi) and not opts.assets:
        ap.error("Use --assets with --demo or --gi")
    out = opts.out.resolve()
    if out.is_relative_to(SHADERS) or opts.mod and out.is_relative_to(opts.mod.resolve()):
        ap.error("Set --out outside the installed game and shader source tree")
    if out.exists():
        raise FileExistsError(out)
    runtime = prepare_assets((opts.assets or EXTRAS).resolve(), opts.mod.resolve() if opts.mod else None,
                             opts.demo, opts.gi)
    build_tool = None if opts.package_only else msbuild(opts.msbuild)
    if build_tool:
        ensure_protobuf(opts.sdk_src)
    logs = out / "build_logs"
    out.mkdir(parents=True)
    logs.mkdir()
    if opts.recompile_shaders:
        compile_shaders(PROGRAMS, opts.jobs, logs)
    if build_tool:
        build(logs, build_tool, opts.jobs)
    package(out, runtime)


if __name__ == "__main__":
    try:
        main()
    except (OSError, ValueError, RuntimeError, subprocess.SubprocessError) as error:
        sys.exit(f"Meridian: {error}")
