"""Check local weather PCF against the Mapbase archive used by HL2RPM.

Only --create-missing writes to the game. Existing artist edits are never
overwritten. Resources stay on the user's machine.
"""
import argparse
from contextlib import redirect_stdout
from hashlib import sha256
import io
from pathlib import Path
import tempfile

import make_weather_pcf as weather
from vpk_list import entries, extract


def graph(doc):
    """Clone assigns new GUIDs. Compare the typed attributes and references."""
    ids = {id(e): i for i, e in enumerate(doc.elements)}

    def value(v):
        if isinstance(v, weather.Element):
            return ("ref", ids[id(v)])
        if isinstance(v, (list, tuple)):
            return tuple(map(value, v))
        return v

    return [(e.type, e.name, [(a.name, a.type, value(a.value)) for a in e.attrs])
            for e in doc.elements]


def check(mod, archive=None, create=False):
    archive = archive or mod.parent / "mapbase_shared" / "shared_content_v7_0_dir.vpk"
    if not mod.is_dir() or not (mod / "gameinfo.txt").is_file():
        raise ValueError(f"Expected a mod with gameinfo.txt at {mod}")
    if not archive.name.lower().endswith("_dir.vpk"):
        raise ValueError("Choose the Mapbase VPK directory file")
    item = next((v for v in entries(str(archive)) if v[0].lower() == "particles/rain_fx.pcf"), None)
    if not item:
        raise ValueError(f"No particles/rain_fx.pcf in {archive.name}")
    target = mod / "particles" / "hl2rpm_weather.pcf"
    with tempfile.TemporaryDirectory(prefix="hl2rpm-weather-") as tmp:
        extract(str(archive), item, tmp)
        rebuilt = Path(tmp) / "hl2rpm_weather.pcf"
        with redirect_stdout(io.StringIO()):
            if weather.main(["make_weather_pcf.py", str(Path(tmp) / item[0]), str(rebuilt)]) != 0:
                raise ValueError("The local PCF builder failed")
        standard = weather.DMX.load(str(rebuilt))
        roots = standard.elements[0].get("particleSystemDefinitions")
        if not roots or len(roots) != 9:
            raise ValueError("Expected four weather systems and five children")
        if not target.exists() and create:
            if not target.resolve().is_relative_to(mod.resolve()):
                raise ValueError("The particle directory resolves outside the mod")
            target.parent.mkdir(exist_ok=True)
            with target.open("xb") as f:
                f.write(rebuilt.read_bytes())
        if not target.is_file():
            raise FileNotFoundError(f"No {target}. Use --create-missing to generate the PCF.")
        actual = weather.DMX.load(str(target))
        if (standard.version != actual.version or graph(standard) != graph(actual)):
            raise ValueError("Installed PCF differs from the weather builder. Original retained.")
        print(f"{target.name}: {len(roots)} systems / {len(actual.elements)} elements")
        print("SHA256", sha256(target.read_bytes()).hexdigest())
        for s in roots:
            print(s.name, s.get("material"))


if __name__ == "__main__":
    cli = argparse.ArgumentParser(description=__doc__)
    cli.add_argument("--mod", required=True, type=Path, help="Installed mod directory")
    cli.add_argument("--archive", type=Path, help="Override shared_content_v7_0_dir.vpk")
    cli.add_argument("--create-missing", action="store_true",
                     help="Only create particles/hl2rpm_weather.pcf if absent")
    opts = cli.parse_args()
    check(opts.mod.resolve(), opts.archive, opts.create_missing)
