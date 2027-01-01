"""Read-only evidence for a normal Library launch, independent of the QA launchers."""
from __future__ import annotations

import argparse
import hashlib
import json
import os
from pathlib import Path
import re
import subprocess
import sys

import city27_release as release


def running_game() -> dict:
    # Do not print command lines, window titles or unrelated module paths.
    if os.name != "nt":
        raise RuntimeError("Inspect the running game on Windows")
    script = r"""
$ErrorActionPreference = 'Stop'
[Console]::OutputEncoding = [Text.UTF8Encoding]::new($false)
$games = @(Get-CimInstance Win32_Process -Filter "Name = 'hl2_win64.exe'")
if ($games.Count -ne 1) { throw 'Expected one Source SDK game' }
$game = $games[0]
$p = Get-Process -Id $game.ProcessId
$start = [DateTimeOffset]$p.StartTime
$names = @('client.dll', 'server.dll', 'game_shader_dx9.dll')
$paths = @($p.Modules | Where-Object { $names -contains $_.ModuleName } |
           ForEach-Object { $_.FileName })
if ($p.HasExited) { throw 'Game exited during inspection' }
@{
    pid = $p.Id
    executable = $p.Path
    started_ms = $start.ToUnixTimeMilliseconds()
    steam = [bool]($game.CommandLine -match '(?:^|\s)(?:"-steam"|-steam)(?:\s|$)')
    paths = $paths
    working_set = $p.WorkingSet64
    private_bytes = $p.PrivateMemorySize64
} | ConvertTo-Json -Compress
"""
    result = subprocess.run(["powershell.exe", "-NoProfile", "-NonInteractive", "-Command", script],
                            stdout=subprocess.PIPE, timeout=30, check=True)
    return json.loads(result.stdout)


def inspect_game(mod: Path, manifest: dict[str, str], process: dict,
                 expect_map: str | None = None, pid: int | None = None) -> dict:
    if not process["steam"] or Path(process["executable"]).name.lower() != "hl2_win64.exe":
        raise ValueError("Expected a Steam launch of the 64-bit game")
    if pid is not None and pid != process["pid"]:
        raise ValueError("Game process changed")
    modules = [Path(p) for p in process["paths"]]
    expected = [f"bin/x64/{name}.dll" for name in release.deploy.DLLS]
    if sorted(modules) != sorted(mod / name for name in expected):
        raise ValueError("The game must load all three DLLs from the installed mod")
    evidence = {k: v for k, v in process.items() if k != "paths"}

    def check(name: str):
        path = release.asset(mod, name)
        digest = release.deploy.fingerprint(path)
        if not digest or digest != manifest.get(name):
            raise ValueError(f"Wrong installed file {name}")
        if path.stat().st_mtime_ns // 10**6 > process["started_ms"]:
            raise ValueError(f"File changed after startup {name}")
        return {"path": str(path), "sha256": digest}

    evidence["modules"] = [dict(dll=Path(name).name, **check(name)) for name in expected]
    if expect_map:
        if expect_map not in {"c27_" + s for s in release.DISTRICTS}:
            raise ValueError("Expected a campaign map")
        # This identifies the latest level sign-on, including reloads. It is not
        # a screenshot or proof the player has completed a route on this map.
        header = release.regular(mod, "demoheader.tmp")
        stamp = header.stat().st_mtime_ns
        if stamp // 10**6 <= process["started_ms"]:
            raise ValueError("Sign-on predates the game")
        data = header.read_bytes()
        match = re.findall(rb'hl2rpm\0(c27_[a-z0-9_]+)\0', data, re.I)
        level = expect_map.encode("ascii")
        if match != [level] or b"maps\\" + level + b".bsp" not in data:
            raise ValueError(f"No unambiguous sign-on for {expect_map}")
        evidence["signon"] = {"map": expect_map, "sha256": hashlib.sha256(data).hexdigest(),
                              "mtime_ns": stamp, "bsp": check(f"maps/{expect_map}.bsp")}
        if header.stat().st_mtime_ns != stamp:
            raise ValueError("Level changed during inspection")
    return evidence


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--mod", required=True, type=Path)
    parser.add_argument("--package", required=True, type=Path)
    parser.add_argument("--sha256", required=True, help="Approved digest of content.sha256")
    parser.add_argument("--expect-map", help="Check the latest sign-on after loading a campaign map")
    parser.add_argument("--pid", type=int, help="Require the process recorded at the main menu")
    args = parser.parse_args()
    manifest = release.read_package(args.package.resolve(), args.sha256)
    record = inspect_game(args.mod.resolve(), manifest, running_game(), args.expect_map, args.pid)
    record["manifest"] = args.sha256.lower()
    print(json.dumps(record, indent=2))


if __name__ == "__main__":
    try:
        main()
    except (OSError, RuntimeError, ValueError, subprocess.SubprocessError) as exc:
        sys.exit(f"City 27 running game: {exc}")
