#!/usr/bin/env python3
"""Reversible local installation of a Meridian x64 build. No Steam downloads or CFG edits."""
from __future__ import annotations

import argparse
import hashlib
import json
import os
from pathlib import Path, PurePosixPath
import re
import shutil
import stat
import struct
import subprocess
import sys
import tempfile

DLLS = ("client", "server", "game_shader_dx9")
RESOURCE = ("hl2rpm_english.txt", "hl2rpm_russian.txt")
FIXED = {"cfg/meridian_960m.cfg", "scripts/meridian_cells.txt",
         "materials/hl2rpm/weather/meridian_noise.vtf", "Play_Deferred_960M.bat",
         "materials/vgui/hl2rpm/menu/wall.vmt",
         *(f"materials/vgui/hl2rpm/menu/transfer_echo.{ext}" for ext in ("vmt", "vtf")),
         *("resource/" + n for n in RESOURCE),
         *(f"bin/x64/{n}.{ext}" for n in DLLS for ext in ("dll", "pdb"))}


def digest(path: Path) -> str:
    with path.open("rb") as f:
        result = hashlib.sha256()
        while chunk := f.read(2**20):
            result.update(chunk)
    return result.hexdigest()


def check64(path: Path):
    with path.open("rb") as f:
        if f.read(2) != b"MZ":
            raise ValueError(f"Not a Windows DLL: {path}")
        f.seek(0x3C)
        f.seek(struct.unpack("<I", f.read(4))[0])
        if f.read(6) != b"PE\x00\x00\x64\x86":
            raise ValueError(f"Not an x64 binary: {path}")


def safe_path(root: Path, name: str) -> Path:
    path = PurePosixPath(name)
    if path.as_posix() != name or any(a in (".", "..") for a in path.parts):
        raise ValueError(f"Unexpected path {name!r}")
    if name not in FIXED and not re.fullmatch(
        r"shaders/fxc/[A-Za-z0-9_]+\.vcs|maps/rpm_gate_(?:plaza|station)\.bsp|maps/fpgi/[A-Za-z0-9_-]+\.fpgi", name
    ):
        raise ValueError(f"Path outside runtime assets: {name!r}")
    dest = root / path
    if dest.resolve() != dest or not dest.resolve().is_relative_to(root):
        raise ValueError(f"Unexpected symlink or junction: {dest}")
    if dest.exists() and not dest.is_file():
        raise ValueError(f"Expected a file: {dest}")
    return dest


def validate_game(mod: Path):
    if not (mod/"gameinfo.txt").is_file() or not (mod/"bin/x64/client.dll").is_file():
        raise RuntimeError(f"Not an installed x64 mod: {mod}")
    if os.name == "nt":
        check = subprocess.check_output(["tasklist", "/fi", "imagename eq hl2_win64.exe", "/nh"])
        if b"hl2_win64.exe" in check.lower():
            raise RuntimeError("Close hl2_win64 before updating game files")


def fingerprint(path: Path):
    return digest(path) if path.is_file() else None


def atomic_copy(src: Path, dst: Path, expected: str):
    dst.parent.mkdir(parents=True, exist_ok=True)
    # Rename on the same volume after verification. A failed copy never
    # truncates the previous DLL or the user's shader.
    fd, tmp = tempfile.mkstemp(dir=dst.parent, prefix=".meridian-", suffix=".tmp")
    os.close(fd)
    tmp = Path(tmp)
    try:
        shutil.copy2(src, tmp)
        if digest(tmp) != expected:
            raise ValueError(f"Verification failed for {src}")
        tmp.replace(dst)
    finally:
        if tmp.is_file() and not (tmp.stat().st_mode & stat.S_IWRITE):
            tmp.chmod(tmp.stat().st_mode | stat.S_IWRITE)
        tmp.unlink(missing_ok=True)


def read_manifest(folder: Path, filename: str, *, path=safe_path) -> dict:
    entries = json.loads((folder/filename).read_text(encoding="utf-8"))
    keys = [n.lower() for n in entries]
    if not entries or len(set(keys)) != len(keys):
        raise ValueError(f"Empty or ambiguous manifest {folder}")
    for name in entries:
        path(folder, name)
    return entries


def install(stage: Path, mod: Path, backup: Path, apply=False):
    files = read_manifest(stage, "files.json")
    return install_manifest(stage, mod, backup, files, apply)


def install_manifest(stage: Path, mod: Path, backup: Path, files: dict, apply=False,
                     *, path=safe_path, post_check=None, previous=None):
    """Commit a validated runtime file set. Keep the same path policy on rollback."""
    validate_game(mod)
    if (backup.exists() or backup.is_relative_to(mod) or backup.is_relative_to(stage)
            or stage.is_relative_to(mod) or mod.is_relative_to(stage)):
        raise ValueError("Choose a new backup directory outside the mod and the package")
    if not all(f"bin/x64/{name}.dll" in files for name in DLLS):
        raise ValueError("The 3 x64 DLLs must come from the same build")
    changes = {}
    for name, new in files.items():
        src = path(stage, name)
        dst = path(mod, name)
        if not src.is_file() or not src.stat().st_size or digest(src) != new:
            raise ValueError(f"Incomplete or changed package file: {name}")
        if name.endswith(".dll"):
            check64(src)
        before = fingerprint(dst)
        if before != new:
            if previous is not None and name in previous and before != previous[name]:
                raise ValueError(f"Installed material changed since staging: {name}")
            changes[name] = dict(old=before, new=new)
    adds = sum(item["old"] is None for item in changes.values())
    print(f"{len(files)} files verified, {len(changes)-adds} updates, {adds} additions")
    if not apply or not changes:
        return changes
    backup.mkdir(parents=True)
    for name, item in changes.items():
        if item["old"]:
            atomic_copy(path(mod, name), path(backup, name), item["old"])
    (backup/"backup.json").write_text(json.dumps(changes, indent=2), encoding="utf-8")
    print(f"Rollback files in {backup}")
    validate_game(mod)
    try:
        for name, item in changes.items():
            dst = path(mod, name)
            if fingerprint(dst) != item["old"]:
                raise RuntimeError(f"File changed during installation: {dst}")
            atomic_copy(path(stage, name), dst, item["new"])
        for name, new in files.items():
            if fingerprint(path(mod, name)) != new:
                raise RuntimeError(f"Post-install check failed: {name}")
        if post_check is not None:
            post_check()
    except BaseException:
        restore(backup, mod, True, path=path)
        raise
    return changes

def restore(backup: Path, mod: Path, apply=False, *, path=safe_path):
    validate_game(mod)
    changes = read_manifest(backup, "backup.json", path=path)
    rollback = []
    protected = []
    for name, item in changes.items():
        before = item["old"]
        if before is not None and digest(path(backup, name)) != before:
            raise ValueError(f"Damaged backup: {name}")
        state = fingerprint(path(mod, name))
        if state == before:
            continue
        if state != item["new"]:
            protected.append(name)
            continue
        rollback.append(name)
    if protected:
        raise RuntimeError("Refusing to overwrite edited files: " + ", ".join(protected))
    print(f"{len(rollback)} changes to undo")
    if apply:
        for name in reversed(rollback):
            dst = path(mod, name)
            if fingerprint(dst) != changes[name]["new"]:
                raise RuntimeError(f"File changed during restore: {dst}")
            before = changes[name]["old"]
            if before is None:
                dst.unlink()
            else:
                atomic_copy(path(backup, name), dst, before)
            if fingerprint(dst) != before:
                raise RuntimeError(f"Post-restore check failed for {name}")
    return rollback


def main():
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument("action", choices=("install", "restore"))
    ap.add_argument("--mod", required=True, type=Path)
    ap.add_argument("--package", type=Path)
    ap.add_argument("--backup", required=True, type=Path)
    ap.add_argument("--apply", action="store_true", help="Make changes. Otherwise only validate.")
    opts = ap.parse_args()
    mod, backup = opts.mod.resolve(), opts.backup.resolve()
    if opts.action == "install":
        if not opts.package:
            ap.error("install needs --package")
        install(opts.package.resolve(), mod, backup, opts.apply)
    else:
        restore(backup, mod, opts.apply)


if __name__ == "__main__":
    try:
        main()
    except (OSError, KeyError, TypeError, ValueError, RuntimeError, struct.error, subprocess.SubprocessError) as e:
        sys.exit(f"Meridian: {e}")
