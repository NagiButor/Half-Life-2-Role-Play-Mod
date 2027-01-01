"""Files for the two civilian chair libraries and their exact shared hooks.

Only the thin HL2RPM wrappers are replaceable. Their base animation
libraries remain in the local mount. Bind both to the tested manifest.
"""
import hashlib
import re
import struct

from dlgedit.world.mdl import read_includes, read_sequences

RIGS = ("female", "male")
EXTENSIONS = (".mdl", ".vvd", ".dx90.vtx")
POLICY = "models/city27/parcel_mount.sha256"
HOOK = {s: f"models/humans/{s}_shared" for s in RIGS}
ADDON = {s: f"models/city27/rpm_{s}_parcel" for s in RIGS}
ASSETS = {stem + ext for stem in (*HOOK.values(), *ADDON.values()) for ext in EXTENSIONS}
BASE = {s: [f"models/hl2rpm/anims/mb_{s}_shared.mdl", f"models/hl2rpm/anims/rpm_{s}_anims.mdl"] for s in RIGS}
MOUNT = {p for names in BASE.values() for p in names}
SEQUENCES = [("rpm_parcel_chair_" + part, "") for part in ("enter", "idle", "exit")]


def _read(read, stem):
    data = read(stem + ".mdl")
    if len(data) < 344 or data[:4] != b"IDST" or struct.unpack_from("<I", data, 76)[0] != len(data):
        raise ValueError(f"Invalid animation header {stem}")
    for ext, offset, magic in ((".vvd", 8, b"IDSV"), (".dx90.vtx", 16, None)):
        raw = read(stem + ext)
        if (magic and not raw.startswith(magic)) or raw[offset:offset+4] != data[8:12]:
            raise ValueError(f"Mixed animation set {stem}{ext}")
    return data


def verify_rig(read, skel, *, old=False):
    hook = _read(read, HOOK[skel])
    includes = read_includes(hook)
    chain = [*BASE[skel], ADDON[skel] + ".mdl"]
    if read_sequences(hook) != [(f"rpm_{skel}_hook", "")]:
        raise ValueError(f"Expected an HL2RPM citizen wrapper for {skel}")
    if old and includes == BASE[skel]:
        return
    if includes != chain:
        raise ValueError(f"Changed animation order or custom model for {skel}")
    lib = _read(read, ADDON[skel])
    if read_includes(lib) or read_sequences(lib) != SEQUENCES:
        raise ValueError(f"Invalid parcel library for {skel}")


def mount_policy(mod):
    """Describe the compatible predecessor files without modifying the mount."""
    def source(name):
        return (mod / name).read_bytes()

    present = set()
    for s in RIGS:
        verify_rig(source, s, old=True)
        if read_includes(source(HOOK[s] + ".mdl")) != BASE[s]:
            present.add(s)
    rows = []
    for name in sorted(MOUNT | ASSETS):
        path = mod / name
        optional = any(name.startswith(ADDON[s] + ".") for s in RIGS if s not in present)
        if optional and path.exists():
            raise ValueError(f"Unmanaged parcel model in mod: {name}")
        digest = "-" if optional else hashlib.sha256(source(name)).hexdigest()
        rows.append(f"{digest}  {name}\n")
    return "".join(rows).encode("ascii")


def bind_mount(mod, work):
    data = mount_policy(mod)
    policy = work / POLICY
    policy.parent.mkdir(parents=True, exist_ok=True)
    policy.write_bytes(data)
    return policy


def check(stage, mod, files, regular):
    if not ((ASSETS | {POLICY}) & files.keys()):
        return {}
    if not (ASSETS | {POLICY}) <= files.keys():
        raise ValueError("Incomplete citizen animation package")
    policy = regular(stage, POLICY).read_bytes()
    if hashlib.sha256(policy).hexdigest() != files[POLICY]:
        raise ValueError("Changed citizen animation manifest")
    expected = {}
    for row in policy.decode("ascii").splitlines():
        digest, _, name = row.partition("  ")
        empty = digest == "-" and any(name.startswith(prefix + ".") for prefix in ADDON.values())
        if name not in MOUNT | ASSETS or name in expected or not (empty or re.fullmatch("[a-f0-9]{64}", digest)):
            raise ValueError("Invalid citizen animation predecessor")
        expected[name] = None if empty else digest
    if expected.keys() != MOUNT | ASSETS:
        raise ValueError("Missing citizen animation predecessor")
    for name in MOUNT:
        if hashlib.sha256(regular(mod, name).read_bytes()).hexdigest() != expected[name]:
            raise ValueError(f"Animation base changed after staging: {name}")

    def staged(name):
        raw = regular(stage, name).read_bytes()
        if hashlib.sha256(raw).hexdigest() != files[name]:
            raise ValueError(f"Changed citizen animation: {name}")
        return raw

    for s in RIGS:
        verify_rig(staged, s)
    return {k: expected[k] for k in ASSETS}
