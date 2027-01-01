"""Validate the playable campaign before staging local files."""

import struct
import tempfile
import unittest
from pathlib import Path
from unittest.mock import patch

from story import make_project
from stage_campaign import stage_dialogue, check_gestures, check_graph, assemble, menu_startup, check_routes, preview_profile
from doorways import atlas
from world.meridian_cells import manifest


def ain(edges, ids=(3, 1, 2)):
    data = bytearray(struct.pack("<iii", 37, 41, len(ids)))
    data.extend(bytes(61 * len(ids)))
    data.extend(struct.pack("<i", len(edges)))
    for a, b, flags in edges:
        data.extend(struct.pack("<hhB9x", a, b, flags))
    for i in ids:
        data.extend(struct.pack("<i", i))
    return bytes(data)


class GestureTest(unittest.TestCase):
    def setUp(self):
        directory = tempfile.TemporaryDirectory()
        self.addCleanup(directory.cleanup)
        self.story = Path(directory.name)
        self.script = self.story / "scripts/npcs/c27_worker.txt"
        self.script.parent.mkdir(parents=True)
        self.script.write_text(
            '"NPC" { "targetname" "c27_worker" "model" "models/worker.mdl" '
            '"packages" { "1" { "arrival_gesture" "GestureButton" } } }', encoding="utf-8")
        self.vcd = self.story / "scenes/dialogs/c27_worker/english/10.vcd"
        self.vcd.parent.mkdir(parents=True)
        self.scene = 'event gesture "an arbitrary label"\n{\n time 0.1 1.0\n param "g_lefthandmotion"\n}'
        self.vcd.write_text(self.scene, encoding="utf-8")
        reader = patch("stage_campaign.sequence_names", return_value=[
            ("G_lefthandmotion", "ACT_IDLE"), ("GestureButton", "")])
        self.read = reader.start()
        self.addCleanup(reader.stop)

    def test_validate_params_and_post_in_same_library(self):
        self.assertEqual(check_gestures(self.story, None), 2)
        self.read.assert_called_once_with(None, "models/worker.mdl")

    def test_wrong_citizen_rig(self):
        self.vcd.write_text(self.scene.replace("g_lefthandmotion", "g_left_openhand"), encoding="utf-8")
        with self.assertRaisesRegex(ValueError, "worker.mdl.*g_left_openhand"):
            check_gestures(self.story, None)

    def test_bad_post_or_missing_dialog_parameter(self):
        self.read.return_value = [("G_lefthandmotion", "")]
        with self.assertRaisesRegex(ValueError, "GestureButton"):
            check_gestures(self.story, None)
        self.vcd.write_text(self.scene.replace("param", "param2"), encoding="utf-8")
        with self.assertRaisesRegex(ValueError, "Missing gesture parameter"):
            check_gestures(self.story, None)


class StagedVoiceTest(unittest.TestCase):
    def setUp(self):
        workspace = tempfile.TemporaryDirectory()
        self.addCleanup(workspace.cleanup)
        self.root = Path(workspace.name)
        self.wave = Path("sound/dialogs/c27_zora/english/33.wav")
        self.scene = Path("scenes/dialogs/c27_zora/english/33.vcd")
        self.files = {path: self.root / path for path in (self.wave, self.scene)}
        for file in self.files.values():
            file.parent.mkdir(parents=True)
        self.files[self.wave].write_bytes(b"first take")
        self.line = ('  event speak "dialogs\\c27_zora\\english\\33.wav"\n'
                     '  {\n    time 0 4.2\n    param "dialogs\\c27_zora\\english\\33.wav"\n  }\n'
                     '  event gesture "nod"\n  {\n    param "hg_nod_right"\n  }\n')
        self.files[self.scene].write_text(self.line, encoding="utf-8")

    def test_updated_pcm_gets_a_new_source_cache_entry(self):
        def bake():
            result = stage_dialogue(self.files, self.root/"release")
            name, = [k for k in result if k.suffix == ".wav"]
            self.assertIs(result[name], self.files[self.wave])
            text = result[self.scene].read_text(encoding="utf-8")
            self.assertEqual(text, self.line.replace("33.wav", name.name))
            self.assertEqual(self.files[self.scene].read_text(encoding="utf-8"), self.line)
            self.assertNotIn(self.wave, result)
            return name
        first = bake()
        self.assertEqual(first, bake())
        self.files[self.wave].write_bytes(b"later take")
        self.assertNotEqual(first, bake())

    def test_ambient_sound_and_scene_share_the_versioned_take(self):
        npc = Path("scripts/npcs/c27_zora.txt")
        source = self.files[npc] = self.root/npc
        source.parent.mkdir(parents=True)
        original = '\t"sound" "dialogs/c27_zora/english/33.wav"\n\t"sound" "ambient/other.wav"\n'
        source.write_text(original, encoding="utf-8")
        result = stage_dialogue(self.files, self.root/"release")
        take, = [k for k in result if k.suffix == ".wav"]
        self.assertEqual(result[npc].read_text(), original.replace("33.wav", take.name))
        self.assertEqual(source.read_text(), original)
        source.write_text(original.replace("33.wav", "34.wav"), encoding="utf-8")
        with self.assertRaisesRegex(ValueError, "Missing fallback"):
            stage_dialogue(self.files, self.root/"release")

    def test_reject_missing_or_wrong_speech(self):
        with self.assertRaisesRegex(ValueError, "Missing dialogue take"):
            stage_dialogue({self.scene: self.files[self.scene]}, self.root/"release")
        with self.assertRaisesRegex(ValueError, "No speaker scene"):
            stage_dialogue({self.wave: self.files[self.wave]}, self.root/"release")
        for wrong in (self.line.replace("33.wav", "34.wav"), self.line + self.line, ""):
            self.files[self.scene].write_text(wrong, encoding="utf-8")
            with self.assertRaisesRegex(ValueError, "Wrong speaker audio"):
                stage_dialogue(self.files, self.root/"release")


class PlaythroughTest(unittest.TestCase):
    zones = dict(public=[1, 2], booth=[3])

    def test_match_hammer_ids_and_ground_connections(self):
        graph = ain([(2, 1, 1), (0, 1, 2)])
        self.assertEqual(check_graph(graph, 41, 3, self.zones), 2)
        for data in (ain([(2, 1, 2)]), ain([(1, 2, 1), (1, 0, 1)]),
                     ain([(1, 2, 1)], (1, 2, 3)), ain([(2, 1, 1)], (3, 2, 2))):
            with self.assertRaises(ValueError):
                check_graph(data, 41, 3, self.zones)

    def test_reject_bad_graph_before_copy(self):
        data = ain([(1, 2, 1)])
        for broken in (b"", data[:12], data[:100], data[:-1], data + b"x",
                       ain([(2, 3, 1)]), ain([(1, 1, 1)]), ain([(-1, 2, 1)])):
            with self.assertRaises(ValueError):
                check_graph(broken, 41, 3, self.zones)
        with self.assertRaises(ValueError):
            check_graph(data, 42, 3, self.zones)
        with self.assertRaises(ValueError):
            check_graph(data, 41, 4, self.zones)

    def test_character_definitions_are_in_both_exports(self):
        normal = make_project(Path("hl2rpm"))
        test = make_project(Path("hl2rpm"), create=False)
        self.assertTrue(normal.newgame["create"])
        self.assertFalse(test.newgame["create"])
        for build in (normal, test):
            self.assertEqual(len(build.traits), 8)
            self.assertEqual(len(build.perks), 20)
        self.assertIsNot(normal.traits[0].effects, test.traits[0].effects)
        self.assertIsNot(normal.perks[0].effects, test.perks[0].effects)

    def test_startup_keeps_configuration_and_command_line(self):
        rc = b'// startupmenu\r\nexec autoexec.cfg\r\nstuffcmds\r\n'
        self.assertEqual(menu_startup(rc + b' startupmenu \r\n'), rc)
        self.assertEqual(menu_startup(rc), rc)

    def test_vehicle_catalog_requires_exact_stops_and_times(self):
        import copy
        world = copy.deepcopy(atlas())
        maps = set(make_project(Path("hl2rpm")).maps)
        # Synthetic route between ordinary cells also covers a catalog
        # with more than one service from the same stop.
        world["links"]["d_ride_test"] = dict(
            kind="ride", landmark="rpm_d_ride_test", a="square", b="pump",
            ticket="fake_pass", departure="fake_time", at=[34, 5], arrive=[-150, 881],
            minutes=33)
        for start, end in (("square", "pump"), ("pump", "square")):
            world["cells"][start]["links"].append(dict(
                id="d_ride_test", landmark="rpm_d_ride_test", to=world["cells"][end]["map"]))
        with patch("stage_campaign.atlas", return_value=world):
            catalog = manifest(world, False)
            check_routes(maps, catalog)
            for field in ('"ticket" "fake_pass"', '"departure" "fake_time"', '"minutes" "33"',
                          '"dx" "-184"', '"dy" "876"'):
                self.assertIn(field, catalog)
                for new in ("", field+"\n"+field, field[:-1]+"1\""):
                    with self.assertRaises(ValueError):
                        check_routes(maps, catalog.replace(field, new))
            service = world["links"]["d_ride_test"]
            del service["departure"]
            service.update(interval=120, first=80)
            repeated = manifest(world, False)
            check_routes(maps, repeated)
            with self.assertRaises(ValueError):
                check_routes(maps, catalog)
            for field in ('"first" "80"', '"interval" "120"'):
                self.assertIn(field, repeated)
                with self.assertRaises(ValueError):
                    check_routes(maps, repeated.replace(field, ""))

    def test_each_house_door_needs_both_maps_and_both_directions(self):
        world = atlas()
        maps = set(make_project(Path("hl2rpm")).maps)
        live = manifest(world, False)
        check_routes(maps, live)
        check_routes(maps, manifest(world, True))
        with self.assertRaisesRegex(ValueError, "c27_pump"):
            check_routes(maps - {"c27_pump"}, live)
        exit_link = '"rpm_d_stairc" "c27_nine"'
        x = world["cells"]["landing"]["origin"][0]
        for broken in (live.replace(exit_link, ""),
                       live.replace(exit_link, exit_link+"\n"+exit_link),
                       live.replace(exit_link, '"rpm_d_stairc" "c27_station"'),
                       live.replace('"c27_landing"\n\t{', '"other_block"\n\t{'),
                       live.replace(f'"x" "{x}"', f'"x" "{x+1}"')):
            self.assertNotEqual(broken, live)
            with self.assertRaises(ValueError):
                check_routes(maps, broken)

    def test_freight_cut_cannot_ship_with_one_way_or_redirected_landmarks(self):
        maps = set(make_project(Path("hl2rpm")).maps)
        catalog = manifest(atlas(), False)
        check_routes(maps, catalog)
        for destination in ("c27_road", "c27_industrial"):
            entry = f'"rpm_t12" "{destination}"'
            self.assertEqual(catalog.count(entry), 1)
            with self.assertRaisesRegex(ValueError, destination):
                check_routes(maps - {destination}, catalog)
            for replacement in ("", entry+"\n"+entry, '"rpm_t12" "c27_station"'):
                with self.assertRaises(ValueError):
                    check_routes(maps, catalog.replace(entry, replacement))

    def test_actual_outdoor_bsp_needs_both_touch_brushes_and_level_anchors(self):
        from copy import deepcopy
        from street_routes import validate_streets
        banks = {}
        for name,other,x in (("industrial","road",11547),("road","industrial",-14698)):
            banks["c27_"+name] = {"rpm_t12": {
                "trigger_changelevel": {"map": "c27_"+other, "model": "*14"},
                "trigger_transition": {"model": "*13"},
                "info_landmark": {"origin": f"{x} 4987 112"},
            }}
        validate_streets(banks, atlas())
        with self.assertRaisesRegex(ValueError, "Unpaired"):
            validate_streets({"c27_road": banks["c27_road"]}, atlas())
        for key, what in (("info_landmark", {"origin":"11547 4987 111"}),
                          ("info_landmark", {"origin":"11543 4987 112"}),
                          ("info_landmark", {"origin":"11547 4987 nan"}),
                          ("trigger_transition", {"model":"*14"}),
                          ("trigger_changelevel", {"map":"c27_pump"}),
                          ("trigger_changelevel", {"spawnflags":"2"})):
            broken = deepcopy(banks)
            broken["c27_industrial"]["rpm_t12"][key].update(what)
            with self.assertRaises(ValueError):
                validate_streets(broken, atlas())

    def test_rail_corridor_requires_real_departures_and_return_stops(self):
        from copy import deepcopy
        from street_routes import validate_streets
        world = deepcopy(atlas())
        banks = {"c27_station": {}, "c27_industrial": {}}
        for tag in ("d_ride_works","d_ride_west"):
            link = world["links"][tag]
            lm = link["landmark"]
            for key in (link["a"], link["b"]):
                x,y = link["anchors"][key]
                anchor = banks[world["cells"][key]["map"]][lm] = {
                    "info_landmark": {"origin": f"{x} {y} 48"},
                    "info_target": {"origin": f"{x} {y} 5"},
                    "trigger_transition": {"model": "*2"}}
                if key == link["a"]:
                    anchor["trigger_changelevel"] = {
                        "model": "*3", "map": world["cells"][link["b"]]["map"],
                        "targetname": lm+"_travel", "spawnflags": "2"}
        validate_streets(banks,world)
        for end,part,change in (
                ("station","trigger_changelevel",{"map": "c27_pump"}),
                ("station","trigger_changelevel",{"spawnflags": "0"}),
                ("station","trigger_changelevel",{"targetname": "wrong"}),
                ("station","trigger_changelevel",{"model": "*2"}),
                ("industrial","info_target",{"origin": "-1076 -1355 0"}),
                ("industrial","info_landmark",{"origin": "436 1069 48"}),
                ("industrial","trigger_changelevel",{"model": "*3"}),
                ("industrial","trigger_transition",{"model": ""})):
            with self.subTest(end=end, part=part, change=change), self.assertRaises(ValueError):
                broken = deepcopy(banks)
                broken["c27_"+end]["rpm_d_ride_works"].setdefault(part,{}).update(change)
                validate_streets(broken,world)
        for stops in banks.values():
            del stops["rpm_d_ride_west"]
        del world["links"]["d_ride_west"]
        with self.assertRaisesRegex(ValueError,"Missing rail"):
            validate_streets(banks,world)

    def test_only_complete_deferred_bakes_enable_timed_probes(self):
        base = (b"// r_deferred_pcc 1\r\nr_deferred_pcc_debug 0\r\n"
                b"r_deferred_pcc 1 // local\r\nr_deferred_ibl_local_cubemap 1\r\n")
        for modes in ([], [None], ["forwardplus"], ["deferred", None], ["deferred", "forwardplus"]):
            self.assertEqual(preview_profile(base, modes), base)
        self.assertEqual(preview_profile(base, ["deferred"] * 6),
                         base.replace(b"1 // local", b"2 // local"))
        self.assertEqual(preview_profile(b"r_deferred_pcc 1\n", ["deferred"]), b"r_deferred_pcc 2\n")
        for bad in (b"", base * 2):
            with self.assertRaises(ValueError):
                preview_profile(bad, ["deferred"])

    def test_planar_water_is_scoped_to_baked_preview(self):
        base = (b"r_deferred_pcc 1\n// r_weather_puddle_planar 0\nr_weather_puddles 1\n"
                b"r_weather_puddle_planar 0 // wet ground\n")
        target = base.replace(b"pcc 1", b"pcc 2").replace(b"0 // wet", b"1 // wet")
        self.assertEqual(preview_profile(base, ["deferred"] * 6), target)
        self.assertEqual(preview_profile(base, ["deferred", None]), base)
        with self.assertRaises(ValueError):
            preview_profile(base + b"r_weather_puddle_planar 0\n", ["deferred"])

    def test_floor_upgrade_requires_exact_generated_predecessor(self):
        import numpy as np
        import pbr_convert as pbr
        from stage_campaign import stage_floor_tiles

        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            mod = root / "mod"
            tiles = Path("materials/pbr/tile")
            (mod / tiles).mkdir(parents=True)
            source = mod / "materials/tile"
            source.mkdir()
            old = tiles / "tilefloor010d_mrao.vtf"
            custom = tiles / "tilefloor012a_mrao.vtf"
            rgba = np.full((64, 64, 4), [112, 127, 141, 255], np.uint8)
            rgba[::8, :, :3] = 48
            for k in ("tilefloor010d", "tilefloor012a"):
                pbr.write_vtf(source / (k + ".vtf"), rgba)
            decoded = pbr.decode_vtf_bytes((source / "tilefloor010d.vtf").read_bytes())[0]
            original = pbr.delight_and_generate_pbr(decoded, "tile/tilewall010d")[1]
            pbr.write_vtf(mod / old, original, is_srgb=False)
            (mod / custom).write_bytes(b"hand painted")
            before = (mod / old).read_bytes()
            with patch("stage_campaign.GameFS", sources=[]):
                updated = stage_floor_tiles(mod, root / "sdk", root / "new")
                self.assertEqual((mod / old).read_bytes(), before)
                self.assertEqual((mod / custom).read_bytes(), b"hand painted")
                self.assertEqual(set(updated), {old, tiles / "managed.sha256"})
                second = updated[old].read_bytes()
                self.assertNotEqual(second, before)
                (mod / old).write_bytes(second)
                repeated = stage_floor_tiles(mod, root / "sdk", root / "repeat")
                self.assertEqual({k: f.read_bytes() for k, f in updated.items()},
                                 {k: f.read_bytes() for k, f in repeated.items()})

    def test_keep_previous_save_tree(self):
        with tempfile.TemporaryDirectory() as root:
            folder = Path(root)
            save = folder / "hl2rpm/save/quick.sav"
            save.parent.mkdir(parents=True)
            save.write_bytes(b"local playthrough")
            with self.assertRaises(FileExistsError):
                assemble(*(folder,) * 7)
            self.assertEqual(save.read_bytes(), b"local playthrough")
