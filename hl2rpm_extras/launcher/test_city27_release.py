"""Exercise campaign install/restore on a disposable synthetic Source mod."""
from pathlib import Path
import struct
import tempfile
import unittest
from unittest.mock import patch

import city27_release as city


def put(dst, data):
    dst.parent.mkdir(exist_ok=True, parents=True)
    dst.write_bytes(data)


class Campaign(unittest.TestCase):
    def setUp(self):
        tmp = tempfile.TemporaryDirectory()
        self.addCleanup(tmp.cleanup)
        root = Path(tmp.name).resolve()
        self.mod = root / "live"
        self.package = root / "approved"
        self.stage = self.package / "hl2rpm"
        self.backup = root / "rollback"
        self.manifest = self.package / "content.sha256"
        for mocked in (patch("meridian_deploy.subprocess.check_output", return_value=b""),
                       patch.object(city, "DISTRICTS", ["station"]),
                       patch.object(city, "shaders", return_value={"shaders/fxc/one.vcs"}),
                       patch.object(city, "BASE", {}),
                       patch.object(city, "check_fpgi")):
            mocked.start()
            self.addCleanup(mocked.stop)
        setup = {
            "cfg/config.cfg": b"bind f5 jpeg",
            "cfg/autoexec.cfg": b"personal stuff",
            "cfg/valve.rc": b"exec autoexec.cfg\nstartupmenu\n",
            "cfg/chapter1.cfg": b"map gm_c17map",
            "bin/x64/client.dll": b"old",
            "save/slot1.rpmsav": b"progress",
            "save/_session/test.sav": b"areas",
            "gameinfo.txt": (b'game+mod+addon "|gameinfo_path|custom/*"\n'
                             b'game+mod+mod_write+default_write_path "|gameinfo_path|."\n'
                             b'gamebin "|gameinfo_path|bin"\n'),
        }
        self.original = setup
        for key, data in setup.items():
            put(self.mod / key, data)
        for key in city.REQUIRED | city.KEEP | city.shaders():
            put(self.stage / key, b"MZ" + bytes(58) + struct.pack("<I", 64) + b"PE\0\0\x64\x86")
        put(self.stage / "gameinfo.txt", city.mount_game(self.mod).encode())
        put(self.stage / "cfg/valve.rc", b"exec autoexec.cfg\n")
        put(self.stage / "cfg/chapter1.cfg", b"map c27_station\n")
        put(self.stage / "scripts/rpg/newgame.txt", b'"map" "c27_station"\n"create" "1"')
        put(self.stage / "maps/c27_station.bsp", b"VBSP" + bytes(1028) + struct.pack("<i", 9))
        put(self.stage / "maps/graphs/c27_station.ain", struct.pack("<iii", 37, 9, 20))
        put(self.stage / "maps/fpgi/c27_station.fpgi", b"probe")
        put(self.stage / "scripts/world/c27_station.txt",
            b'"World" { "refs" { "1" { "type" "npc" "npc" "c27_visitor" } } }')
        for i in range(5):
            put(self.stage / f"materials/maps/c27_station/fplus_tod/c-32_2_50_t{i}.vtf", b"capture")
        put(self.stage / "scripts/dialogs/c27_visitor.txt", b"visitor")
        put(self.stage / "scripts/npcs/c27_visitor.txt", b'"NPC" { "targetname" "c27_visitor" }')
        self.voice = "dialogs/c27_visitor/english/returning"
        tag = city.hashlib.sha256(b"audio").hexdigest()[:16]
        sound = f"{self.voice}_{tag}.wav"
        put(self.stage / "sound" / sound, b"audio")
        put(self.stage / "scenes" / (self.voice + ".vcd"), f'param "{sound}"\n'.encode())
        self.sign()
        # No loose QA content or locally generated private CFG may be published.
        put(self.stage / "cfg/config.cfg", b"do not install")
        put(self.stage / "save/slot1.rpmsav", b"temporary run")

    def sign(self):
        rows = [f"{city.deploy.digest(p)}  hl2rpm/{p.relative_to(self.stage).as_posix()}\n"
                for p in self.stage.rglob("*") if p.is_file()]
        self.manifest.write_bytes("".join(sorted(rows)).encode())
        self.sha = city.deploy.digest(self.manifest)

    def install(self, apply=True):
        return city.release(self.package, self.sha, self.mod, self.backup, apply)

    def restore(self):
        return city.deploy.restore(self.backup, self.mod, True, path=city.asset)

    def assert_original(self):
        self.assertEqual({p.relative_to(self.mod).as_posix(): p.read_bytes()
                          for p in self.mod.rglob("*") if p.is_file()}, self.original)

    def add_tiles(self):
        name = "materials/pbr/tile/tilefloor010d_mrao.vtf"
        self.original[name] = b"previous"
        put(self.mod / name, self.original[name])
        put(self.stage / name, b"candidate")
        before = city.deploy.digest(self.mod / name)
        put(self.stage / city.TILE_POLICY, f"{before}  {name}\n".encode("ascii"))
        # Sign only the extra preview assets. The fixture includes local
        # controls and a temporary save created after initial staging.
        extra = "".join(f"{city.deploy.digest(self.stage / k)}  hl2rpm/{k}\n"
                        for k in (name, city.TILE_POLICY))
        self.manifest.write_bytes(self.manifest.read_bytes() + extra.encode("ascii"))
        self.sha = city.deploy.digest(self.manifest)
        return name

    def add_citizen_hooks(self):
        pack = city.parcel_release

        def model(root, key, names, includes, crc):
            data = bytearray(1520)
            struct.pack_into("<4sii", data, 0, b"IDST", 48, crc)
            struct.pack_into("<ii", data, 188, len(names), 400)
            struct.pack_into("<ii", data, 336, len(includes), 352)

            def field(base, offset, text):
                struct.pack_into("<i", data, base + offset, len(data) - base)
                data.extend(text.encode("ascii") + b"\0")
            for i, name in enumerate(includes):
                field(352 + i * 8, 4, name)
            for i, name in enumerate(names):
                field(400 + i * 212, 4, name)
            struct.pack_into("<I", data, 76, len(data))
            put(root / (key + ".mdl"), data)
            put(root / (key + ".vvd"), b"IDSV" + bytes(4) + data[8:12])
            put(root / (key + ".dx90.vtx"), bytes(16) + data[8:12])

        for name in pack.MOUNT:
            put(self.mod / name, b"existing animations")
        for rig in pack.RIGS:
            hook, addon = pack.HOOK[rig], pack.ADDON[rig]
            model(self.mod, hook, [f"rpm_{rig}_hook"], pack.BASE[rig], 111)
            model(self.stage, hook, [f"rpm_{rig}_hook"], [*pack.BASE[rig], addon + ".mdl"], 222)
            model(self.stage, addon, [s for s, _ in pack.SEQUENCES], [], 333)
        pack.bind_mount(self.mod, self.stage)
        for key in pack.ASSETS | pack.MOUNT:
            if (self.mod / key).exists():
                self.original[key] = (self.mod / key).read_bytes()
        extra = "".join(f"{city.deploy.digest(self.stage / k)}  hl2rpm/{k}\n"
                        for k in sorted(pack.ASSETS | {pack.POLICY}))
        self.manifest.write_bytes(self.manifest.read_bytes() + extra.encode("ascii"))
        self.sha = city.deploy.digest(self.manifest)

    def test_stage_replaces_only_shared_citizen_wrappers_and_rolls_back(self):
        self.add_citizen_hooks()
        pack = city.parcel_release
        self.install()
        city.release(self.package, self.sha, self.mod)
        self.assertFalse((self.mod / pack.POLICY).exists())
        for key in pack.MOUNT:
            self.assertEqual((self.mod / key).read_bytes(), self.original[key])
        # A subsequent pack can be built against the newly installed chain.
        pack.bind_mount(self.mod, self.package / "subsequent")
        self.restore()
        self.assert_original()

    def test_unmatched_citizen_model_and_mass_replacements_are_rejected(self):
        self.add_citizen_hooks()
        pack = city.parcel_release
        with self.assertRaises(ValueError):
            city.asset(self.mod, "models/humans/group01/female_01.mdl")
        with self.assertRaises(ValueError):
            city.asset(self.mod, "models/police_animations.mdl")
        files = city.read_package(self.package, self.sha)
        for name in (pack.POLICY, pack.ADDON["male"] + ".vvd", pack.HOOK["female"] + ".mdl"):
            with self.assertRaisesRegex(ValueError, "Incomplete citizen"):
                pack.check(self.stage, self.mod, {k: v for k, v in files.items() if k != name}, city.regular)
        key = pack.HOOK["female"] + ".dx90.vtx"
        put(self.stage / key, bytes(20))
        files[key] = city.deploy.digest(self.stage / key)
        with self.assertRaisesRegex(ValueError, "Mixed animation"):
            pack.check(self.stage, self.mod, files, city.regular)
        self.assert_original()

    def test_changed_or_new_local_animation_stops_publish(self):
        self.add_citizen_hooks()
        pack = city.parcel_release
        for name in (pack.HOOK["male"] + ".mdl", pack.ADDON["male"] + ".vvd", pack.BASE["female"][0]):
            with self.subTest(name=name):
                dest = self.mod / name
                put(dest, b"local edit")
                with self.assertRaises(ValueError):
                    self.install()
                self.assertFalse(self.backup.exists())
                self.assertEqual(dest.read_bytes(), b"local edit")
                if name in self.original:
                    put(dest, self.original[name])
                else:
                    dest.unlink()
        self.assert_original()

    def test_ambient_line_uses_matching_scene_and_versioned_fallback(self):
        key = "dialogs/c27_visitor/english/bark_wait"
        voice = key + "_" + city.hashlib.sha256(b"nearby").hexdigest()[:16] + ".wav"
        npc = self.stage / "scripts/npcs/c27_visitor.txt"
        script = ('"NPC" { "targetname" "c27_visitor" "barks" { "wait" { "choreo" "scenes/' + key +
                  '" "sound" "' + voice + '" } } }')
        files = city.read_package(self.package, self.sha)
        put(npc, script.encode())
        for name, text in (("scenes/"+key+".vcd", f'param "{voice}"\n'.encode()),
                           ("sound/"+voice, b"nearby")):
            dest = city.asset(self.stage, name)
            put(dest, text)
            files[name] = city.deploy.digest(dest)
        city.check_content(self.stage, files)
        for wrong in (script.replace(voice, key+".wav"), script.replace("bark_wait", "bark_other"), '"NPC" { "targetname" "c27_visitor" }'):
            put(npc, wrong.encode())
            with self.assertRaisesRegex(ValueError, "ambient"):
                city.check_content(self.stage, files)

    def test_wordless_actor_does_not_hide_missing_speech(self):
        files = city.read_package(self.package, self.sha)
        key = "scripts/npcs/c27_porter.txt"
        role = b'"NPC" { "targetname" "c27_porter" "stock_speech" "none" "silent_role" "1" }'
        put(self.stage / key, role)
        files[key] = city.deploy.digest(self.stage / key)
        city.check_content(self.stage, files)
        for bad in (role.replace(b'silent_role', b'role'), role.replace(b'none', b'all'),
                    role.replace(b'c27_porter', b'c27_other'), role.replace(b'}', b'"bark_sets" "wait" }')):
            put(self.stage / key, bad)
            with self.assertRaises(ValueError):
                city.check_content(self.stage, files)
        put(self.stage / key, role)
        broken = files.copy()
        del broken["scripts/dialogs/c27_visitor.txt"]
        with self.assertRaisesRegex(ValueError, "dialogue"):
            city.check_content(self.stage, broken)
        with self.assertRaisesRegex(ValueError, "dialogue"):
            city.check_content(self.stage, {**files, "scripts/dialogs/c27_porter.txt": "extra"})

    def test_unresolved_world_ref_is_rejected_before_copy(self):
        path = self.stage / "scripts/world/c27_station.txt"
        put(path, b'"World" { "refs" { "75" { "type" "npc" "npc" "c27_porter" } } }')
        files = city.read_package(self.package, self.sha)
        with self.assertRaisesRegex(ValueError, "c27_porter.*c27_station.*75"):
            city.check_content(self.stage, files)
        self.assertEqual((self.mod / "bin/x64/client.dll").read_bytes(), b"old")

    def test_incomplete_model_cannot_replace_a_saved_case(self):
        files = city.read_package(self.package, self.sha)
        put(self.stage / "scripts/world/c27_station.txt",
            b'"World" { "refs" { "61" { "type" "container" "model" "models/city27/case.mdl" } } }')
        with self.assertRaisesRegex(ValueError, "Missing container files"):
            city.check_content(self.stage, files)
        stem = "models/city27/case"
        mdl = bytearray(736)
        mdl[:4] = b"IDST"
        struct.pack_into("<I", mdl, 76, len(mdl))
        struct.pack_into("<II", mdl, 188, 2, 240)
        for i, label in enumerate((b"loot_open", b"loot_close")):
            at = 664 + i * 16
            struct.pack_into("<i", mdl, 244+i*212, at-240-i*212)
            mdl[at:at+len(label)] = label
        color = "materials/"+stem
        parts = {stem+".mdl": mdl, stem+".vvd": b"IDSV"+bytes(16), stem+".dx90.vtx": bytes(20),
                 stem+".phy": struct.pack("<5I", 16,0,1,0,0),
                 color+".vmt": b'"VertexLitGeneric" { "$basetexture" "models/city27/case" }',
                 color+".vtf": b"texture"}
        for name, data in parts.items():
            put(self.stage / name, data)
            files[name] = city.deploy.digest(self.stage / name)
        city.check_content(self.stage, files)
        with self.assertRaisesRegex(ValueError, "Missing container texture"):
            city.check_content(self.stage, {k:v for k,v in files.items() if k != color+".vtf"})
        put(self.stage / (stem+".mdl"), mdl.replace(b"loot_open", b"case_idle"))
        with self.assertRaisesRegex(ValueError, "Missing lid"):
            city.check_content(self.stage, files)
        put(self.stage / (stem+".phy"), struct.pack("<5I", 16,0,1,1,0))
        with self.assertRaisesRegex(ValueError, "Mismatched"):
            city.check_content(self.stage, files)

    def test_existing_converter_tiles_roundtrip(self):
        name = self.add_tiles()
        self.install()
        self.assertEqual((self.mod / name).read_bytes(), b"candidate")
        self.assertFalse((self.mod / city.TILE_POLICY).exists())
        city.release(self.package, self.sha, self.mod)
        self.assertFalse(city.release(self.package, self.sha, self.mod, self.backup.parent / "second", True))
        self.restore()
        self.assert_original()

    def test_floor_edit_after_staging_prevents_install(self):
        name = self.add_tiles()
        put(self.mod / name, b"artist edit")
        self.original[name] = b"artist edit"
        with self.assertRaisesRegex(ValueError, "Installed material changed"):
            self.install()
        self.assertFalse(self.backup.exists())
        self.assert_original()

    def test_no_unmanaged_pbr_replacement(self):
        name = self.add_tiles()
        with self.assertRaisesRegex(ValueError, "predecessor"):
            city.previous_tiles(self.stage, {name: city.deploy.digest(self.stage / name)})
        put(self.stage / city.TILE_POLICY, b"")
        with self.assertRaisesRegex(ValueError, "predecessor"):
            self.install()
        for bad in ("materials/pbr/tile/tilewall010d_mrao.vtf", "materials/pbr/tile/tilefloor010d_nm.vtf",
                    "materials/pbr/tile/tilefloor010d_mrao.vmt", city.TILE_POLICY):
            with self.subTest(bad=bad), self.assertRaises(ValueError):
                city.asset(self.mod, bad)
        self.assert_original()

    def test_roundtrip(self):
        self.install(False)
        self.assertFalse(self.backup.exists())
        self.assert_original()
        self.install()
        for key in ("cfg/config.cfg", "cfg/autoexec.cfg", "gameinfo.txt",
                    "save/slot1.rpmsav", "save/_session/test.sav"):
            self.assertEqual((self.mod / key).read_bytes(), self.original[key])
        self.assertEqual((self.mod / "cfg/chapter1.cfg").read_bytes(), b"map c27_station\n")
        self.assertNotIn(b"startupmenu", (self.mod / "cfg/valve.rc").read_bytes())
        city.release(self.package, self.sha, self.mod)
        self.assertFalse(city.release(self.package, self.sha, self.mod, self.backup.parent / "second", True))
        self.restore()
        self.assert_original()

    def test_rejects_edit_after_install(self):
        self.install()
        put(self.mod / "cfg/chapter1.cfg", b"map other")
        with self.assertRaises(ValueError):
            city.release(self.package, self.sha, self.mod)
        with self.assertRaises(RuntimeError):
            self.restore()
        self.assertEqual((self.mod / "cfg/chapter1.cfg").read_bytes(), b"map other")

    def test_manifest_paths_and_approval(self):
        for name in ("cfg/config.cfg", "cfg/autoexec.cfg", "gameinfo.txt", "save/x.sav", "cfg/../cfg/valve.rc",
                     "maps/c27_station.bsp:side", "/maps/c27_station.bsp", r"maps\c27_station.bsp",
                     "scripts/unknown.cfg", "models/city27/../asset.mdl", "bin/x64/tool.dll"):
            with self.subTest(name=name), self.assertRaises(ValueError):
                city.asset(self.mod, name)
        original = self.manifest.read_bytes()
        self.manifest.write_bytes(original + original.splitlines()[0] + b"\n")
        with self.assertRaisesRegex(ValueError, "playtested"):
            self.install()
        self.sha = city.deploy.digest(self.manifest)
        with self.assertRaisesRegex(ValueError, "duplicate"):
            self.install()
        self.assert_original()

    def test_incomplete_release(self):
        original = self.manifest.read_bytes()
        for item in (b"bin/x64/server.dll", b"shaders/fxc/one.vcs", b"maps/c27_station.bsp",
                     b"maps/graphs/c27_station.ain", b"_t3.vtf", b"returning.vcd", b".wav"):
            self.manifest.write_bytes(b"".join(row for row in original.splitlines(True) if item not in row))
            self.sha = city.deploy.digest(self.manifest)
            with self.subTest(item=item), self.assertRaises(ValueError):
                self.install()
            self.assertFalse(self.backup.exists())
        self.assert_original()

    def test_mounts_custom_and_personal_commands(self):
        f = self.mod / "custom/old/maps/c27_station.bsp"
        put(f, b"old")
        with self.assertRaisesRegex(ValueError, "overrides"):
            self.install()
        f.unlink()
        for key in ("cfg/valve.rc", "cfg/chapter1.cfg", "gameinfo.txt"):
            p = self.mod / key
            p.write_bytes(self.original[key] + b"\ncustom\n")
            with self.assertRaises(ValueError):
                self.install()
            self.assertFalse(self.backup.exists())
            p.write_bytes(self.original[key])
        self.assert_original()

    def test_postcheck_rollback(self):
        real = city.check_mounts

        def stale(*args):
            real(*args)
            if (self.mod / "maps/c27_station.bsp").exists():
                raise RuntimeError("late conflict")
        with patch.object(city, "check_mounts", side_effect=stale):
            with self.assertRaisesRegex(RuntimeError, "late conflict"):
                self.install()
        self.assert_original()


if __name__ == "__main__":
    unittest.main()
