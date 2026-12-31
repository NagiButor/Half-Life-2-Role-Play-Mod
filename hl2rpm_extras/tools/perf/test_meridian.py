import csv
import re
import tempfile
import unittest
from pathlib import Path

import frames
from meridian import HERE, collect_pass_peaks, collect_timeline, read_materials, prepare_route, profile, parse_metrics, steps

TOUR = """// unused|ignored
# shot|ignored
|sv_cheats 1; r_hl2rpm_gpuprof 2
shot,spin|echo BENCH_test
|wait
shot|setang 0 10 0
"""
LOG = "[tour-times] step={} frames=2 seconds=0.040000 fps=50.00 p50_ms=10.000 p95_ms=30.000 p99_ms=30.000 worst_ms=30.000 over60=1\n"


class TourTests(unittest.TestCase):
    def test_temporal_capture_selects_aa_and_has_paired_recordings(self):
        from meridian import temporal_route
        original = (HERE / "meridian_temporal.txt").read_text()
        for mode, quality in (("960m", 4), ("native", 3)):
            tour = temporal_route(original, mode, None, 1280, 720, 90, "ep2_outland_07", True)
            self.assertIn(f"r_deferred_aa {quality};", tour)
            self.assertEqual(tour.count("startmovie "), tour.count("endmovie;"))
            self.assertEqual(len(steps(tour)), 22)
            self.assertIn("script_execute meridian_temporal;", tour)
            self.assertTrue((HERE / "meridian_temporal.nut").is_file())
        for scale, w, map_name, image in ((1, 1280, "ep2_outland_07", True),
                                          (None, 1024, "ep2_outland_07", True),
                                          (None, 1280, "ep2_outland_06", True),
                                          (None, 1280, "ep2_outland_07", False)):
            with self.assertRaises(ValueError):
                temporal_route(original, "native", scale, w, 720, 90, map_name, image)

    def test_pose_fixture_pairs_motion_debug_and_fresh_samples(self):
        from meridian import temporal_route
        original = (HERE / "meridian_temporal_pose.txt").read_text()
        raw = (HERE / "meridian_pose_reference.txt").read_text()
        self.assertIn("r_deferred_aa 0;", raw)
        self.assertEqual(temporal_route(raw, "native", None, 1280, 720, 90, "ep2_outland_07",
                                        True, reference=True), raw)
        with self.assertRaises(ValueError):
            temporal_route(raw, "960m", None, 1280, 720, 90, "ep2_outland_07", True, reference=True)
        for mode, quality in (("960m", 4), ("native", 3)):
            tour = temporal_route(original, mode, None, 1280, 720, 90, "ep2_outland_07", True)
            self.assertIn(f"r_deferred_aa {quality};", tour)
            self.assertEqual(len(steps(tour)), 14)
            self.assertEqual(len(steps(raw)), 10)
            self.assertIn("r_deferred_taa_debug 3;", tour)
            self.assertIn("r_deferred_taa_debug 2;", tour)
            for script in (tour, raw):
                self.assertEqual(script.count("startmovie "), script.count("endmovie;"))
                self.assertIn("script_execute meridian_temporal;", script)
            for command in raw.splitlines():
                if "startmovie " in command:
                    self.assertIn(command, tour)

    def test_pose_benchmark_pairs_the_same_animation_and_camera(self):
        script = (HERE / "meridian_pose_perf.txt").read_text()
        self.assertNotIn("host_framerate", script)
        self.assertNotIn("startmovie", script)
        self.assertEqual(script.count("aaCrew()"), 1)
        self.assertEqual(script.count("cl_weather_tour_spin_speed 6;"), 4)
        order = re.findall(r"r_deferred_motion_pose (\d);", script)
        self.assertEqual("".join(order), "01101001")

    def test_copied_tours_keep_their_bundled_scripts(self):
        from meridian import tour_scripts
        route = (HERE / "meridian_pose_pan.txt").read_text()
        self.assertEqual(tour_scripts(route), ["meridian_temporal.nut"])
        route += '\nshot|SCRIPT_EXECUTE "meridian_wire.nut"; script_execute meridian_temporal\n'
        self.assertEqual(tour_scripts(route), ["meridian_temporal.nut", "meridian_wire.nut"])
        self.assertEqual(tour_scripts("// |script_execute meridian_temporal\n"
                                      "|echo script_execute meridian_wire;script_execute ../other"), [])

    def test_pan_requires_five_animated_models_in_the_actual_log(self):
        from meridian import check_tour_commands
        route = (HERE / "meridian_pose_pan.txt").read_text()
        self.assertNotIn("host_framerate", route)
        self.assertNotIn("startmovie", route)
        self.assertIn("cl_weather_tour_spin_speed 24;", route)
        self.assertEqual(route.count("cl_weather_tour_spin_speed 6;"), 3)
        self.assertNotIn("r_deferred_motion_pose 0", route)
        actor = "Pose probe cheer1 index 1181\r\n"
        check_tour_commands(actor * 5, route)
        for log in ("", actor * 4, actor * 6, actor * 4 + actor.replace("1181", "90"),
                    actor * 5 + "Pose probe failed", actor * 5 + "Pose sequence missing",
                    actor.replace("cheer1", "other") * 5, actor.replace("1181", "-1") * 5):
            with self.assertRaisesRegex(RuntimeError, "matching pose probes"):
                check_tour_commands(log, route)
        check_tour_commands("", "// shot|script aaCrew()\nshot|echo BENCH_idle")

    def test_unknown_renderer_switch_invalidates_a_comparison(self):
        from meridian import check_tour_commands
        route = "|sv_cheats 1; R_DEFERRED_MODEL_LIGHT 0\nshot|r_deferred_model_bounce .45; echo BENCH_model"
        check_tour_commands("Unknown command: old_bind\n", route)
        check_tour_commands("Unknown command: r_csm_other", route + "\n// shot|r_csm_other 0")
        log = 'Unknown command: r_deferred_model_light\nUnknown command: "r_deferred_model_bounce"\n'
        with self.assertRaisesRegex(RuntimeError, "r_deferred_model_bounce, r_deferred_model_light"):
            check_tour_commands(log, route)

    def test_window_size_can_differ_from_desktop(self):
        from meridian import check_output_size
        desktop = "Display mode : 1920 x 1080 (BGRX8888)\n"
        info = dict(width=1600, height=900, backbuffer=[1600, 900])
        check_output_size(desktop, info)
        self.assertEqual(info["display"], [1920, 1080])
        self.assertEqual(info["backbuffer"], [1600, 900])
        forward = dict(width=1600, height=900)
        ok = "[tour-aa] step=1 samples=8 quality=0 back=1600x900\n"
        check_output_size(desktop + ok, forward)
        self.assertEqual(forward["backbuffer"], [1600, 900])
        with self.assertRaises(RuntimeError):
            check_output_size(ok + "[tour-aa] step=2 samples=8 quality=0 back=1600x1000\n", forward)

    def test_measure_lightmaps(self):
        from meridian import read_lightmaps
        with tempfile.TemporaryDirectory() as temp:
            root = Path(temp)
            (root / "unrelated.pfm").write_bytes(b"ignore")
            with self.assertRaises(RuntimeError):
                read_lightmaps(root)
            def write(page, w, h, length, scale=b"-1.0"):
                path = root / f"lightmap-page-{page}.pfm"
                path.write_bytes(f"PF\n{w} {h}\n".encode() + scale + b"\n" + bytes(length))
            write(10, 4, 2, 96)
            write(2, 2, 2, 48)
            pages = read_lightmaps(root)
            self.assertEqual([p["page"] for p in pages["pages"]], [2, 10])
            self.assertEqual(pages["texels"], 12)
            for w, h, n, scale in [(1, 1, 11, b"1"), (0, 1, 0, b"1"), (1, 1, 12, b"nan")]:
                write(2, w, h, n, scale)
                with self.assertRaises(ValueError):
                    read_lightmaps(root)

    def test_capture(self):
        route = prepare_route(TOUR, True, False, 7)
        self.assertNotIn("gpuprof 2", route)
        self.assertIn("rpm_record_frames 300", steps(route)[1][1])
        report = parse_metrics(LOG.format(1) + LOG.format(3), route)
        self.assertEqual([m["label"] for m in report], ["test", "step3"])
        self.assertEqual(report[0]["over60_pct"], 50)

    def test_prefixed_metric(self):
        text = LOG.format(1) + "BENCH_draining " + LOG.format(3)
        self.assertEqual([r["step"] for r in parse_metrics(text, TOUR)], [1, 3])

    def test_timeline(self):
        rows = [dict(frame=10+i, seconds=t, frame_ms=dt) for i, (t, dt) in enumerate(
            ((.01, 10), (.03, 20), (.07, 40), (.08, 10)))]
        stats = [{"step": 1, "label": "day"}, {"step": 2, "label": "night"}]
        log = "".join(f"[tour-cut] step={k} frame={v}\n" for k, v in enumerate([5, 9, 11]))
        a, b = collect_timeline(log, rows, stats)
        self.assertEqual(a["frames"], 2)
        self.assertEqual(b["label"], "night")
        self.assertEqual(b["peak_after_cut"], .04)
        self.assertEqual(b["worst"]["frame"], 12)
        self.assertEqual(collect_timeline("", rows, stats), [])
        with self.assertRaises(ValueError):
            collect_timeline(log + log, rows, stats)

    def test_renderer_manifest_catches_an_old_shader_with_new_dlls(self):
        import json
        from meridian import DLLS, renderer_files

        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            (root / "bin/x64").mkdir(parents=True)
            for dll in DLLS:
                (root / "bin/x64" / dll).write_bytes(dll.encode("ascii"))
            program = root / "shaders/fxc/hl2rpm_postfx_ps30.vcs"
            program.parent.mkdir(parents=True)
            program.write_bytes(b"new")
            manifest = root / "files.json"
            entries = renderer_files(root)
            manifest.write_text(json.dumps({**entries, "maps/test.bsp": "not a shader"}))
            self.assertEqual(renderer_files(root, manifest), entries)
            program.write_bytes(b"old")
            with self.assertRaisesRegex(ValueError, "hl2rpm_postfx"):
                renderer_files(root, manifest)
            program.unlink()
            with self.assertRaisesRegex(ValueError, "hl2rpm_postfx"):
                renderer_files(root, manifest)
            manifest.write_text("{}")
            with self.assertRaisesRegex(ValueError, "client.dll"):
                renderer_files(root, manifest)

    def test_material_and_weather_inputs_are_pinned_when_present(self):
        import json
        from meridian import DLLS, RENDER_INPUTS, renderer_files
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            for name in [*("bin/x64/" + n for n in DLLS), "shaders/fxc/test.vcs"]:
                path = root / name
                path.parent.mkdir(exist_ok=True, parents=True)
                path.write_bytes(name.encode("ascii"))
            manifest = root / "renderer.json"
            binaries = renderer_files(root)
            manifest.write_text(json.dumps(binaries))
            for name in RENDER_INPUTS:
                path = root / name
                path.parent.mkdir(exist_ok=True, parents=True)
                path.write_bytes(b"current")
                full = renderer_files(root, manifest)
                self.assertIn(name, full)
                manifest.write_text(json.dumps(full))
                path.write_bytes(b"stale")
                with self.assertRaisesRegex(ValueError, path.stem):
                    renderer_files(root, manifest)
                path.unlink()
                with self.assertRaisesRegex(ValueError, path.stem):
                    renderer_files(root, manifest)
                manifest.write_text(json.dumps(binaries))

    def test_flicker_runs_need_matching_camera_tracks(self):
        from meridian_flicker import validate_run, CLIPS
        entries = [{"label": "prepare"} for _ in range(9)]
        meta = dict(map="ep2_outland_07", width=1920, height=1080, fov_desired=90, steps=entries)
        log = '"r_deferred_gi" = "1"\n'
        for clip, step in CLIPS.items():
            entries[step - 1]["label"] = clip
            log += f"BENCH_{clip} [tour-spin] step={step} sample=0 fps=60 yaw=0.000000\n"
            yaw = 15.05 if clip.endswith("m") else 0
            log += f"[tour-spin] step={step} sample=86 fps=60 yaw={yaw:.6f}\n"
        validate_run(meta, log)
        for bad in (log.replace("15.050000", "9.5"), log.replace("sample=86", "sample=60"),
                    log.replace("fps=60", "fps=30"), log.replace('"1"', '"0"')):
            with self.assertRaises(ValueError):
                validate_run(meta, bad)
        with self.assertRaises(ValueError):
            validate_run({**meta, "steps": entries[:-1]}, log)

    def test_chainlink_requires_both_passes_and_the_recorded_pan(self):
        from meridian_chainlink import validate_run
        entries = [{"label": "setup"} for _ in range(13)]
        meta = dict(map="ep2_outland_07", mode="960m", width=1280, height=720,
                    fov_desired=90, steps=entries)
        lines = []
        for offset, name in enumerate(("single", "layers")):
            for i, (clip, speed) in enumerate((("hold", 0), ("pan", 4), ("turn", 19))):
                step = 3 + offset * 6 + i * 2
                entries[step - 1]["label"] = f"{name}_{clip}"
                for tick in (0, 30, 65):
                    lines.append(f"[tour-spin] step={step} sample={tick} fps=60 yaw={tick * speed/60:.6f}")
        log = "\n".join(lines)
        validate_run(meta, log)
        for bad in (log.replace("fps=60", "fps=30"), log.replace("9.500000", "8.0"),
                    log[:log.rfind("\n")]):
            with self.assertRaises(ValueError):
                validate_run(meta, bad)
        for wrong in (dict(steps=entries[:-1]), dict(width=1920), dict(fov_desired=75)):
            with self.assertRaises(ValueError):
                validate_run({**meta, **wrong}, log)

    def test_hands_survive_specular_switch_and_material_reload(self):
        from check_meridian import check_hands
        log = "[weapon] active 'weapon_pistol', vm drawn 1\n" * 9
        for key in ("citizen", "citizen", "worker", "worker", "hazmat", "hazmat", "hev", "citizen"):
            path = "models/weapons/v_hand/"
            path += "v_hand_sheet" if key == "hev" else "hl2rpm/v_hand_sheet_" + key
            log += f"    $basetexture: found 1 type 3 texture {path}\n"
            log += f"    $bumpmap: found 1 type 3 texture {path}_normal\n"
        self.assertEqual(check_hands(log)["suit_samples"], 8)
        for bad in (log.replace("drawn 1", "drawn 0", 1), log.replace("worker_normal", "citizen_normal", 1),
                    log.replace("found 1", "found 0", 1)):
            with self.assertRaises(ValueError):
                check_hands(bad)

    def test_builtin_tours(self):
        for path in HERE.glob("meridian_*.txt"):
            tour = path.read_text(encoding="utf-8")
            route = prepare_route(tour, True, False, 11)
            self.assertEqual(route.count("rpm_record_frames"), 1)
            self.assertNotRegex(route, r"gpuprof\s+[12]")
            self.assertNotIn("rpm_record_frames", prepare_route(tour, False, False, 11))

    def test_invalid(self):
        with self.assertRaises(ValueError):
            prepare_route("not a route", False, True, 10)
        with self.assertRaises(ValueError):
            prepare_route(TOUR, True, True, 200)
        with self.assertRaises(ValueError):
            parse_metrics(LOG.format(3) + LOG.format(1), TOUR)
        with self.assertRaises(RuntimeError):
            parse_metrics(LOG.format(1), TOUR)
        with self.assertRaises(ValueError):
            parse_metrics(LOG.format(1).replace("fps=50", "fps=nan"), TOUR)

    def test_profile(self):
        self.assertIn("r_hl2rpm_renderscale 0.75000", profile("960m", None, .75))
        self.assertIn("r_hl2rpm_renderscale 1\n", profile("native", None))
        self.assertIn("r_forwardplus 1\n", profile("forwardplus", None))
        self.assertIn("r_deferred 0\n", profile("forward", None))
        with self.assertRaises(ValueError):
            profile("960m", None, 2.0)

    def test_laptop_profile_matches_menu(self):
        """The standalone launcher and both VGUI tabs use the same settings."""
        path = HERE.parents[2] / "game/client/hl2rpm_options_graphics.cpp"
        src = path.read_text(encoding="utf-8", errors="replace")
        cfg = {}
        for line in (HERE / "meridian_960m.cfg").read_text().splitlines():
            if not line.strip() or line.startswith("//"):
                continue
            key, value = line.split()
            self.assertNotIn(key, cfg)
            cfg[key] = float(value)
        cfg.update({
            "__hl2rpm_local_probe": cfg["r_deferred_ibl_local_cubemap"] * (1 + cfg["r_deferred_pcc"]),
            "__hl2rpm_env_probe": cfg["r_deferred_env_probe"],
            "__hl2rpm_water": cfg["r_deferred_water_views"] * (2 - cfg["r_deferred_water_reuse"]),
            "__hl2rpm_rain": cfg["r_weather_rain"] * cfg["r_weather_rain_density"],
            "__hl2rpm_ssr": max(cfg["r_deferred_reflections"], cfg["r_weather_ssr"], cfg["r_deferred_glass_ssr"]),
        })
        for tab, start, count in (("Gfx", 1, 19), ("Fx", 0, 19)):
            table = src.split(f"s_psz{tab}DefConVars[", 1)[1].split("};", 1)[0]
            keys = re.findall(r'"([_a-zA-Z0-9]+)"', table)
            presets = src.split(f"s_fl{tab}DefPresets[", 1)[1].split("};", 1)[0]
            values = re.findall(r"\{([^{}]*)\},\s*// GTX 960M", presets)
            self.assertEqual(len(values), 1)
            numbers = [float(s.strip().rstrip("f")) for s in values[0].split(",")]
            self.assertEqual(len(numbers), count)
            for key, value in zip(keys[start:start + count], numbers, strict=True):
                self.assertEqual(cfg[key], value, key)
        self.assertEqual(cfg["mat_motion_blur_enabled"], 0)
        self.assertNotIn("r_weather_motes", cfg)
        self.assertNotIn("FXD_MOTES", src)

    def test_no_camera_dust(self):
        root = HERE.parents[2] / "game/client"
        for name in ("deferred/viewrender_deferred.cpp", "weather/weather_render.cpp"):
            src = (root / name).read_text(encoding="utf-8", errors="replace")
            self.assertNotIn("WeatherRender_Motes", src)
            self.assertNotIn("g_pMatMotes", src)
        for path in HERE.glob("*.txt"):
            self.assertNotIn(b"r_weather_motes", path.read_bytes(), path.name)

    def test_materials(self):
        with tempfile.TemporaryDirectory() as tmp:
            file = Path(tmp) / "materials.tsv"
            file.write_text("material\tworkflow\tmrao\tnormal\theight\thd\n"
                            "brick\tmrao\tbrick_mrao\tbrick_n\t\t\nwood\tscalar\t\t\t\t\n", encoding="utf-8")
            msg = "[pbr-summary] enabled=1 surfaces=2 MRAO=1"
            result = read_materials(file, msg)
            self.assertEqual((result["mrao"], result["scalar"], result["normal"]), (1, 1, 1))
            with self.assertRaises(RuntimeError):
                read_materials(file, msg.replace("surfaces=2", "surfaces=3"))

    def test_packed_layers(self):
        with tempfile.TemporaryDirectory() as tmp:
            file = Path(tmp) / "materials.tsv"
            log = "[pbr-summary] enabled=1 surfaces=3 MRAO=3"
            table = ("material\tworkflow\tmrao\tnormal\theight\thd\tbase2\tmrao2\tno_puddle\n"
                     "grass\tmrao\troad_mat\t\t\t\tgrass_t\tgrass_mat\t3\n"
                     "dune\tmrao\t\t\t\t\tsand_t\tsand_mat\t1\n"
                     "road\tmrao\troad_mat\t\t\t\troad_t\t\t0\n")
            file.write_text(table, encoding="utf-8")
            result = read_materials(file, log)
            self.assertEqual((result["mrao"], result["blends"], result["packed_second"], result["packed_pairs"]),
                             (3, 3, 2, 1))
            for invalid in (table.replace("sand_t", ""), table.replace("sand_mat", ""), table.replace("\t3\n", "\t4\n")):
                file.write_text(invalid, encoding="utf-8")
                with self.assertRaises(ValueError):
                    read_materials(file, log)

    def test_previous_model_export(self):
        with tempfile.TemporaryDirectory() as tmp:
            file = Path(tmp) / "materials.tsv"
            log = "[pbr-summary] enabled=1 surfaces=1 MRAO=0"
            row = ("material\tshader\tworkflow\tmrao\tnormal\theight\thd\tno_puddle\n"
                   "car\tDEFERRED_MODEL\tscalar\t\t\t\t\t-1\n")
            file.write_text(row, encoding="utf-8")
            self.assertEqual(read_materials(file, log)["surfaces"], 1)
            file.write_text(row.replace("_MODEL", "_BRUSH"), encoding="utf-8")
            with self.assertRaises(ValueError):
                read_materials(file, log)

    def test_glass_masks(self):
        with tempfile.TemporaryDirectory() as tmp:
            file = Path(tmp) / "materials.tsv"
            log = "[pbr-summary] enabled=1 surfaces=3 MRAO=1"
            params = ("material\tworkflow\tmrao\tnormal\theight\thd\tglass_mask\n"
                      "panes\tmrao\tpanes_mrao\t\t\t\t2\n"
                      "pane\tscalar\t\t\t\t\t5\n"
                      "metal\tscalar\t\t\t\t\t0\n")
            file.write_text(params, encoding="utf-8")
            result = read_materials(file, log)
            self.assertEqual((result["glass"], result["mrao"], result["surfaces"]), (2, 1, 3))
            file.write_text(params.replace("\t2\n", "\t6\n"), encoding="utf-8")
            with self.assertRaises(ValueError):
                read_materials(file, log)

    def test_view_timings(self):
        with tempfile.TemporaryDirectory() as tmp:
            f = Path(tmp) / "view.csv"
            header = ",".join(frames.VIEW_FIELDS)
            f.write_text(header + "\n7,.015,15,0,0,0,0,0,0,.3,10.2\n", encoding="ascii")
            self.assertEqual(frames.read_capture(f)[0]["after_view_ms"], 4.5)
            f.write_text(header + "\n7,.015,15,0,0,0,0,0,0,4,14\n", encoding="ascii")
            with self.assertRaises(ValueError):
                frames.read_capture(f)

    def test_pass_diagnostic(self):
        route = prepare_route(TOUR.replace("gpuprof 2", "gpuprof 0"), True, False, 8, passes=True)
        self.assertIn("gpuprof 2", route)
        self.assertNotIn("gpuprof 0", route)
        self.assertEqual(route.count("rpm_record_frames 300"), 1)
        with self.assertRaises(ValueError):
            prepare_route(TOUR, True, False, 8, gpu=True, passes=True)

    def test_pass_peaks(self):
        with tempfile.TemporaryDirectory() as temp:
            path = Path(temp) / "example.csv"
            with path.open("w", newline="") as stream:
                w = csv.writer(stream)
                w.writerow(frames.QUEUE_FIELDS)
                for i in range(1, 4):
                    w.writerow([i, i*.01, 10, 1, 2, 3, 0, 70, 0, 1, 7,
                                8, 10 if i > 1 else 0, i+120, .6, 4])
            rows = frames.read_capture(path)
            self.assertEqual(rows[-1]["worker_ms"], 4)
            markers = ("[gpu-peak] seq=117 ms=50.123 | warmup 17.23/12.34\n"
                       "[gpu-peak] seq=122 ms=8.000 over60=1/70 | csm0 1.23/2.34 | sky 3.00/3.05\n"
                       "[render-peak] seq=121 ms=4.000 | gbuffer 1.78\n"
                       "[view-peak] seq=110 ms=36.000 | early 17.12\n"
                       "[view-peak] seq=121 ms=5.000 | lighting 1.78\n"
                       "[view-peak] seq=123 ms=19.345 | lighting 12.00 | csm 10.00\n")
            peaks = collect_pass_peaks(markers, rows)
            self.assertEqual(len(peaks["gpu"]), 1)
            self.assertEqual(peaks["gpu"][0]["passes"]["csm0"], 1.23)
            self.assertEqual(peaks["render"][0]["frame"], 1)
            self.assertEqual([x["frame"] for x in peaks["view"]], [3, 1])
            self.assertEqual(peaks["view"][0]["passes"], {"lighting": 12., "csm": 10.})
            self.assertEqual(peaks["view"][0]["ms"], 19.345)
            with self.assertRaises(RuntimeError):
                collect_pass_peaks(markers, [])
            path.write_text(path.read_text().replace(",122,", ",192,"))
            with self.assertRaises(ValueError):
                frames.read_capture(path)

    def test_gpu_clock(self):
        route = prepare_route(TOUR, True, True, 7, gpu=True)
        self.assertIn("gpuprof 3", route)
        self.assertNotIn("gpuprof 2", route)
        with tempfile.TemporaryDirectory() as tmp:
            f = Path(tmp) / "paired.csv"
            with f.open("w", newline="") as stream:
                w = csv.writer(stream)
                w.writerow(frames.GPU_FIELDS)
                for i in range(1, 102):
                    w.writerow([i, i * .01, 10, 1, 2, 3, 0, 90, 0, 1, 7,
                                9, 0 if i == 51 else 20 if i == 21 else 10])
            result = frames.summarize(frames.read_capture(f))
            self.assertEqual(result["slowest_60"]["fps"], 100)
            self.assertIsNone(result["gpu"]["slowest_60"])
            self.assertEqual(result["gpu"]["periods"], 100)
            self.assertEqual(result["gpu"]["worst_frame"], 21)
            self.assertEqual(result["gpu"]["late_pct"], 1)
            self.assertEqual(result["gpu"]["fps"], 99.01)
            with f.open("a") as stream:
                stream.write("102,1.02,10,1,2,3,0,90,0,1,7,12,9\n")
            with self.assertRaises(ValueError):
                frames.read_capture(f)

    def test_trace(self):
        with tempfile.TemporaryDirectory() as tmp:
            file = Path(tmp) / "frames.csv"
            with file.open("w", newline="") as f:
                rows = csv.writer(f)
                rows.writerow(frames.FIELDS)
                for n, seconds, ms in [(1, .01, 10), (2, .03, 20), (3, .06, 30), (4, .07, 10)]:
                    rows.writerow([n, seconds, ms, 0, 0, 0, 10, 45, 0])
            stats = frames.summarize(frames.read_capture(file))
            self.assertEqual(stats["fps"], 57.14)
            self.assertEqual(stats["p50_ms"], 10.)
            self.assertEqual(stats["p99_ms"], 30.)
            self.assertEqual(stats["longest_late_run"], 2)
            with file.open("a") as f:
                f.write("4,0.08,10,0,0,0,10,45,0\n")
            with self.assertRaises(ValueError):
                frames.read_capture(file)


class RenderChecks(unittest.TestCase):
    def test_air_transmittance(self):
        from check_meridian import verify_sky
        sky = {"S75H1P1v0": 2400, "S100H1P1v6": 2090, "S75H1P1v7": 2350}
        self.assertEqual(verify_sky(sky)["blue_samples"][-1], 2350)
        sky["S75H1P1v7"] = 0
        with self.assertRaises(ValueError):
            verify_sky(sky)

    def test_resize_must_end_with_exact_pair(self):
        from check_meridian import verify_frame_sizes
        native = ('1366', '768')
        low = ('1024', '576')
        verify_frame_sizes([native, low], 1366, 768)
        for sizes in ([], [native], [low, native], [native, ('1364', '768')]):
            with self.subTest(sizes=sizes), self.assertRaises(ValueError):
                verify_frame_sizes(sizes, 1366, 768)

    def test_both_lamps_survive_the_turn(self):
        from check_meridian import verify_lamps
        cold, warm, dark = (73, 89, 95), (153, 126, 92), (52, 52, 52)
        scene = {"pair0Lamp2": (cold, warm), "coldoff": (dark, warm),
                 "warmoff": (cold, dark), "back": (cold, warm)}
        self.assertEqual(verify_lamps(scene)["cold_drop_blue"], 43)
        for label in ("coldoff", "back"):
            with self.subTest(label=label), self.assertRaises(ValueError):
                verify_lamps(dict(scene, **{label: (dark, dark)}))


class LaptopPresetTests(unittest.TestCase):
    def test_preset_matches_cfg(self):
        # Compare all numerical choices to the launch file, including
        # grouped controls such as SSR, local cubemaps and water reuse.
        cpp = (HERE.parents[2] / "game/client/hl2rpm_options_graphics.cpp").read_text(
            encoding="utf-8", errors="replace")
        def body(name):
            return cpp.split(name+"[", 1)[1].split("{", 1)[1].split("};", 1)[0]
        defaults = re.findall(r'\{\s*"(\w+)",\s*([\d.]+)f\s*\}', body("s_DeferredLaptopDefaults"))
        expected = {name:float(value) for name, value in defaults}
        self.assertEqual(len(defaults),len(expected))
        for mode, start, end in (("Gfx",1,-2),("Fx",0,-2)):
            keys = re.findall(r'"(\w+)"', body("s_psz"+mode+"DefConVars"))[start:end]
            row = re.findall(r'\{([^}]+)\},\s*// GTX 960M',body("s_fl"+mode+"DefPresets"))
            self.assertEqual(len(row), 1)
            values = [float(v.strip().rstrip("f")) for v in row[0].split(",")]
            self.assertEqual(len(keys),len(values))
            self.assertFalse(set(keys).intersection(expected))
            expected.update(zip(keys,values))
        expected.update(mat_queue_mode=2,mat_motion_blur_enabled=0)
        probe = expected.pop("__hl2rpm_local_probe")
        water = expected.pop("__hl2rpm_water")
        rain = expected.pop("__hl2rpm_rain")
        ssr = expected.pop("__hl2rpm_ssr")
        expected.update(r_deferred_env_probe=expected.pop("__hl2rpm_env_probe"),
                        r_deferred_ibl_local_cubemap=int(probe>0), r_deferred_pcc=probe-1,
                        r_deferred_water_views=int(water>0), r_deferred_water_reuse=int(water==1),
                        r_weather_rain=int(rain>0), r_weather_rain_density=rain, r_weather_ssr=ssr,
                        r_deferred_reflections=int(ssr>0), r_deferred_glass_ssr=int(ssr>0))
        # The launcher explicitly chooses the renderer and hardware HDR.
        # Deferred needs MSAA disabled when the device is created.
        expected.update(r_forwardplus=0, r_deferred=1, mat_hdr_level=2, mat_antialias=0, mat_aaquality=0)
        cfg = (HERE / "meridian_960m.cfg").read_text(encoding="utf-8")
        rows = [s.split() for s in cfg.splitlines() if s.strip() and not s.startswith("//")]
        self.assertEqual(len(set(k for k,v in rows)),len(rows))
        self.assertEqual(expected,{k:float(v) for k,v in rows})


class StationTests(unittest.TestCase):
    def test_metering(self):
        from check_meridian import verify_meter
        shots = [line.split("BENCH_")[-1] for line in (HERE / "meridian_meter.txt").read_text().splitlines()
                 if line.startswith("shot|")]
        levels = dict(lampMean=(.015, 2), lampArea=(.015, 2), lampReturn=(.015, 2),
                      streetMean=(.04, 2), streetArea=(.126, 1.26), streetClear=(.126, 1.26),
                      streetHalf=(.126, 1.26), skyArea=(.177, 1.01))
        self.assertCountEqual(shots, levels)
        means = dict.fromkeys(levels, 90)
        means["streetMean"] = 110
        self.assertEqual(verify_meter((levels, means))["street_drop"], 20)
        for key, bad in (("lampArea", (.048, 2)), ("lampReturn", (.030, 2)),
                         ("streetArea", (.040, 2)), ("streetHalf", (.085, 1.6)),
                         ("skyArea", (.055, 2))):
            with self.subTest(key=key), self.assertRaises(ValueError):
                verify_meter(({**levels, key: bad}, means))
        with self.assertRaises(ValueError):
            verify_meter((levels, {**means, "streetMean": 90}))

    def test_negative_controls(self):
        from check_meridian import verify_station_metrics
        good = dict(sky_texels=6144, sky_misses=0, screen_std=20, screen_delta=5,
                    glass_pixels=5120, pcc_fraction=.91, raw_fraction=.89,
                    reflection_delta=13, projection_delta=6, fog_delta=22,
                    storm_delta=18, night_delta=126)
        self.assertEqual(verify_station_metrics(good), good)
        for metric in good:
            bad = dict(good)
            bad[metric] = 1 if metric == "sky_misses" else 0
            with self.subTest(metric=metric), self.assertRaises(ValueError):
                verify_station_metrics(bad)

    def test_checkpoint(self):
        from check_meridian import verify_checkpoint
        text = (HERE / "meridian_checkpoint.txt").read_text(encoding="utf-8")
        shots = [s for s in text.splitlines() if s.startswith("shot|")]
        self.assertEqual(len(shots), 6)
        self.assertTrue(all("setang -6 -45 0" in line for line in shots))
        labels = [s.split("BENCH_")[-1] for s in shots]
        samples = {key: dict(left=[83, 109, 104], right=[83, 109, 105],
                             wall=[160, 166, 175]) for key in labels}
        self.assertEqual(verify_checkpoint(samples)["checkpoint"], samples)
        for key in labels:
            for side in ("left", "right"):
                for rgb in ([182, 187, 190], [0, 0, 0], [49, 81, 82]):
                    bad = {**samples, key: {**samples[key], side: rgb}}
                    with self.subTest(key=key, side=side, rgb=rgb), self.assertRaises(ValueError):
                        verify_checkpoint(bad)

    def test_station_steps(self):
        script = (HERE / "meridian_station_check.txt").read_text(encoding="utf-8")
        rows = steps(prepare_route(script, False, False, 4))
        labels = [re.search(r"BENCH_(\w+)", cmd)[1] for flags, cmd in rows if "shot" in flags]
        self.assertEqual(len(labels), 14)
        self.assertEqual(len(set(labels)), len(labels))
        self.assertIn("r_deferred_sky_verify", script)
        self.assertIn("r_deferred_facade_debug 2", script)
        poses = []
        for flags, command in rows:
            if "shot" not in flags:
                continue
            with self.subTest(label=command.split("BENCH_")[-1]):
                pos = re.search(r"(?:^|;)[ ]*setpos ([^;]+);", command)
                angle = re.search(r"(?:^|;)[ ]*setang ([^;]+);", command)
                self.assertIsNotNone(pos)
                self.assertIsNotNone(angle)
                poses.append((pos[1], angle[1]))
        for group in (poses[:3], poses[3:9], poses[9:]):
            self.assertEqual(len(set(group)), 1)
        self.assertEqual(len(set(poses)), 3)


class AtmosphereChecks(unittest.TestCase):
    def test_room_visibility_is_independent_of_daylight_and_probes(self):
        from check_meridian import verify_rooms
        good = dict(near=[33, 35, 38], far=[30, 32, 36], day=[143, 129, 140], proxy=[141, 103, 154],
                    half=31, dawn=[23, 24], dusk=[21, 24], cut=.3, sun=.4, pcc=2.6, reopen=.5)
        verify_rooms(good)
        for key, value in (("far", [54, 32, 36]), ("far", [30, 4, 36]), ("proxy", [143, 51, 145]),
                           ("half", 58), ("dawn", [23, 45]), ("dusk", [22, 6]), ("cut", 8.0),
                           ("sun", 23.0), ("reopen", 10.0), ("pcc", 0.0), ("pcc", 60.0)):
            with self.subTest(key=key, value=value), self.assertRaises(ValueError):
                verify_rooms({**good, key: value})

    def test_impacts_drift_light_color_decay_and_shadow_cost(self):
        from check_meridian import verify_impacts
        hit = dict(peak=1, drift=0, radius=128, shadow=False, duration=.328, color=[.38, 1.36, 2.1])
        fire = dict(peak=6.2, drift=0, radius=451, shadow=True, duration=1.5, color=[13, 11, 7])
        good = dict(impactPane=hit, impactRepeat=hit, impactDoor=hit, fire=fire, recovery=.2)
        verify_impacts(good)
        for phase, change in (("impactPane", dict(radius=1400)), ("impactDoor", dict(peak=0)),
                              ("impactRepeat", dict(drift=98)), ("impactPane", dict(shadow=True)),
                              ("impactRepeat", dict(color=fire["color"])), ("impactDoor", dict(duration=.67)),
                              ("fire", dict(radius=128)), ("fire", dict(drift=40)),
                              ("fire", dict(color=hit["color"]))):
            with self.subTest(phase=phase, change=change), self.assertRaises(ValueError):
                verify_impacts({**good, phase: {**good[phase], **change}})
        with self.assertRaises(ValueError):
            verify_impacts({**good, "recovery": 8})

    def test_skylights_and_wall_lamps_using_the_same_material(self):
        from check_meridian import verify_skylights
        good = dict(roof=[48, 148], shed=[35, 151], tile=[29, 30], bench=[12, 14],
                    wall=[223, 159], bunker=[41, 22])
        verify_skylights(good)
        for key, value in (("roof", [229, 169]), ("shed", [232, 174]), ("tile", [74, 38]),
                           ("bench", [38, 19]), ("tile", [29, 4]), ("shed", [36, 45]),
                           ("wall", [38, 145]), ("bunker", [7, 22])):
            with self.subTest(key=key, value=value), self.assertRaises(ValueError):
                verify_skylights({**good, key: value})

    def test_opening_and_both_ends_of_the_portal_fade(self):
        from check_meridian import verify_panels
        good = dict(shine=24, boards=3.3, gap=10., half=6., closed=.7, dark=22,
                    cut=.5, noon=1.3, reopen=1, daylight=75, rafters=14.)
        verify_panels(good)
        for key, value in [('shine', 170), ('boards', .8), ('gap', 1), ('half', 1),
                           ('half', 9.8), ('closed', 6), ('dark', 49), ('cut', 19),
                           ('noon', 80), ('reopen', 8), ('daylight', 24), ('rafters', 0)]:
            with self.subTest(key=key, value=value), self.assertRaises(ValueError):
                verify_panels({**good, key: value})

    def test_paint_does_not_clip_or_lose_its_highlights(self):
        from check_meridian import verify_paint
        good = dict(hood=73, night1=94, night5=106, day0=211, day1=230, day5=217,
                    rain0=58, rain1=33, rain5=55, wet0=33, wet1=14, wet5=33, after1=85)
        verify_paint(good)
        for key, value in (("hood", 213), ("night5", 181), ("night1", 12),
                           ("day1", 255), ("wet0", 66), ("rain1", 244), ("after1", 54)):
            with self.assertRaises(ValueError):
                verify_paint({**good, key: value})

    def test_wire_checks_sampling_region_and_coverage(self):
        from check_meridian import check_wire
        good = dict(left=.101, right=.102, x=.566, y=.433, clear=0, wind=.42, coverage=.152)
        check_wire(good)
        for field, value in [("left", 1), ("right", .02), ("x", .43), ("y", .5), ("clear", .1),
                             ("wind", 0), ("wind", 1), ("coverage", .097), ("coverage", .25)]:
            with self.assertRaises(ValueError):
                check_wire({**good, field: value})

    def test_steam_crosses_roof_and_keeps_lamps_tint_and_emission(self):
        from check_meridian import verify_steam
        observations = dict(outside=[37, 45, 59], inside=[31, 37, 49], noon=[146, 121, 43],
                            lamp=[95, 61, 16], lamp_day=[102, 61, 10], lamp_return=[97, 62, 16],
                            tint=[2, 41, 4], background=[19, 22, 26], emission=[249, 250, 251],
                            probes=[(0, 0, .287), (1, 0, .287), (0, .999, .999)])
        verify_steam(observations)
        bad = [("inside", [201, 174, 45]), ("outside", [2, 2, 0]), ("inside", [41, 37, 10]),
               ("noon", [32, 40, 60]), ("lamp", [33, 28, 17]), ("lamp_return", [30, 38, 49]),
               ("tint", [35, 42, 54]), ("emission", [45, 47, 53]),
               ("probes", [(0, 0, .287), (1, 0, .05), (0, .999, .999)])]
        for key, value in bad:
            with self.subTest(key=key), self.assertRaises(ValueError):
                verify_steam({**observations, key: value})

    def test_legacy_smoke_needs_day_and_night_coverage(self):
        from check_meridian import verify_trail
        good = dict(clearNight=23, startNight=58, night=66, afternoon=174, day=175, again=60, empty=22)
        verify_trail(good)
        for key, value in [("night", 182), ("again", 23), ("startNight", 12), ("empty", 40),
                           ("afternoon", 87), ("day", 5), ("again", 102)]:
            with self.assertRaises(ValueError):
                verify_trail({**good, key: value})

    def test_perimeter_and_window_distance(self):
        from check_meridian import verify_perimeter
        good = dict(near=56, mid=54, far=57, noon=180, fence=25, side=24, back=25, night_gain=.697, day_gain=.956)
        verify_perimeter(good)
        for field, value in [('mid', 88), ('far', 32), ('noon', 92), ('back', 36), ('side', 11),
                             ('night_gain', .52), ('day_gain', .70), ('night_gain', .83), ('night_gain', 1)]:
            with self.assertRaises(ValueError):
                verify_perimeter({**good, field: value})

    def test_diffuse_derived_ao_keeps_wall_detail_and_brightness(self):
        from check_meridian import verify_cavity
        good = dict(original=14.6, cavity=13.2, flat=12.6, restored=13.3, shift=.2)
        verify_cavity(good)
        for change in (dict(original=13.2), dict(cavity=14.6), dict(flat=13.2),
                       dict(shift=6), dict(restored=12.6), dict(flat=5.0)):
            with self.subTest(change=change), self.assertRaises(ValueError):
                verify_cavity({**good, **change})

    def test_inactive_aa_targets_are_released(self):
        from check_meridian import verify_aa_cache
        empty = "[aa-cache] hist=00 depth=0 smaa=00\n"
        smaa = "[aa-cache] hist=00 depth=0 smaa=11\n"
        taa = "[aa-cache] hist=11 depth=0 smaa=00\n"
        ldr = "[aa-cache] hist=11 depth=1 smaa=00\n"
        for mode in (0, 1):
            verify_aa_cache(smaa + empty, "fx", mode, 1)
        verify_aa_cache(taa + smaa, "smaa", 2, 1)
        verify_aa_cache(ldr, "ldr", 3, 0)
        verify_aa_cache(taa, "taa", 4, 1)
        for log, mode in ((smaa, 0), (taa, 1), (empty, 2), (ldr, 3),
                          (taa.replace("11", "10"), 4), ("", 0)):
            with self.assertRaises(ValueError):
                verify_aa_cache(log, "retained", mode, 1)

    def test_hdr_wall_tint_does_not_depend_on_object_motion(self):
        from check_meridian import verify_aa_cache
        for mode, hist, smaa in ((0, "00", "00"), (2, "00", "11"), (4, "11", "00")):
            block = (f"[aa] requested={mode} active={mode} motion16=0 material16=1\n"
                     f"[aa-cache] hist={hist} depth=0 smaa={smaa}")
            verify_aa_cache(block, "wide", mode, 1)
            with self.assertRaises(ValueError):
                verify_aa_cache(block.replace("material16=1", "material16=0"), "narrow", mode, 1)
        ldr = "[aa] active=3 motion16=0 material16=0\n[aa-cache] hist=11 depth=1 smaa=00"
        verify_aa_cache(ldr, "ldr", 3, 0)
        with self.assertRaises(ValueError):
            verify_aa_cache(ldr.replace("material16=0", "material16=1"), "ldr16", 3, 0)

    def test_temporal_history_tracks_the_actual_mode(self):
        from check_meridian import aa_layout
        for mode in (0, 1, 2):
            self.assertEqual(aa_layout(mode, .75, 1, 1, 1, 1920, 1080),
                             (mode, mode, 1440, 810, 0, 0, 0, 0))
        self.assertEqual(aa_layout(3, 1, 0, 1, 1, 1920, 1080), (3, 3, 1920, 1080, 1920, 1080, 1, 0))
        self.assertEqual(aa_layout(4, .75, 1, 1, 1, 1920, 1080), (4, 4, 1440, 810, 1920, 1080, 0, 1))
        self.assertEqual(aa_layout(3, .75, 1, 0, 0, 1920, 1080), (3, 3, 1440, 810, 1440, 810, 0, 0))

    def test_moving_water_preserves_local_fog_and_restores_weather(self):
        from check_meridian import verify_flood
        good = dict(dive=(10, 47, 47), boundary=(21, 52, 53), ladder=(11, 58, 59),
                    surface=(21, 39, 41), auto=.2, reset=.3, air=1.2, mismatch=41)
        verify_flood(good)
        for key in good:
            bad = ((220, 222, 225) if isinstance(good[key], tuple) else
                   0 if key == "mismatch" else 20)
            with self.subTest(key=key), self.assertRaises(ValueError):
                verify_flood({**good, key: bad})

    def test_tunnel_halo_is_for_daylight_only(self):
        from check_meridian import verify_flare
        good = dict(arrival13=46, tunnel13=75, past13=5, near13=.1,
                    arrival23=.4, tunnel23=.3, past23=.5, near23=.1)
        verify_flare(good)
        for key in good:
            with self.subTest(key=key), self.assertRaises(ValueError):
                verify_flare({**good, key: 82 if key.endswith("23") or key == "near13" else 0})

    def test_converted_metal_and_water_exposure(self):
        from check_meridian import verify_canals_metal
        good = dict(packed=2, converted=10.6, legacy=14.7, reset=10.8, rawBlack=34, black=5,
                    resetDelta=.22, legacyDelta=.2, ladder=[27, 36, 27], edge=[34, 45, 34], pool=[22, 29, 22])
        verify_canals_metal(good)
        for key, value in (("converted", 2), ("reset", 8), ("legacyDelta", 4), ("black", 27),
                           ("edge", [44, 45, 44]), ("ladder", [27, 35, 31]), ("pool", [1, 29, 1])):
            with self.subTest(key=key):
                with self.assertRaises(ValueError):
                    verify_canals_metal({**good, key: value})

    def test_near_plane_at_moving_water_edge(self):
        from check_meridian import verify_moving_edge
        m = dict(bottom=[[14, 4.1]] * 5, steep=[[24, 6], [4.2, 1.6]], far=.4,
                 manual=[16, 16], distances={"lipv1": .118, "clearv1": 6.95})
        verify_moving_edge(m)
        for invalid in (dict(bottom=[[12.6, 10.3]]), dict(steep=[[4, 4]]), dict(far=8),
                        dict(manual=[16, 5]), dict(distances={})):
            with self.assertRaises(ValueError):
                verify_moving_edge({**m, **invalid})

    def test_skybox_motion_does_not_invalidate_local_cover(self):
        from check_meridian import check_wire_perf
        log = "[wire-perf] crossed 72\n[wire-perf] crossed -72\n"
        change = "[rain-cover] 3.300 revision 123 -> 130\n"
        steps = [dict(label=label, seconds=7, frames=630, late_frames=2)
                 for label in ("empty", "right", "debug", "normal", "clear", "left", "rain", "rainClear")]
        self.assertEqual(check_wire_perf(steps, log + 7 * change),
                         dict(refreshes=7, frames=4410, fps=90, late=14))
        for failed in (log, change, log + 317 * change):
            with self.assertRaises(ValueError):
                check_wire_perf(steps, failed)

    def test_pan_matches_both_rotation_speeds(self):
        from meridian_pan import validate_run, CLIPS
        entries = [{"label": "prepare"} for _ in range(7)]
        meta = dict(map="ep2_outland_07", mode="960m", width=1920, height=1080, fov_desired=90, steps=entries)
        log = ""
        for name, (step, speed) in CLIPS.items():
            entries[step - 1]["label"] = name
            for n in (0, 80):
                angle = 160 + n * speed / 60
                log += f"BENCH_{name} [tour-spin] step={step} sample={n} fps=60 yaw={angle:.6f}\n"
        validate_run(meta, log)
        for bad in (log.replace("yaw=162", "yaw=160"), log.replace("yaw=167", "yaw=168"),
                    log.replace("fps=60", "fps=30"), log.replace("sample=80", "sample=50")):
            with self.assertRaises(ValueError):
                validate_run(meta, bad)

    def test_pan_limits_blur_and_halos(self):
        from meridian_pan import REGIONS, verify
        ok = {key: dict(contrast=.71, error=17, overshoot_pct=5) for key in REGIONS}
        verify(dict(slow=ok, sweep=ok))
        for bad in (dict(contrast=.52), dict(contrast=1.2), dict(overshoot_pct=15), dict(error=35)):
            with self.assertRaisesRegex(ValueError, "sweep/tips"):
                verify(dict(slow=ok, sweep={**ok, "tips": {**ok["tips"], **bad}}))

    def test_convergence_needs_two_stationary_tracks_and_one_border(self):
        from meridian_convergence import validate_run, CLIPS
        entries = [{"label": "prepare"} for _ in range(7)]
        meta = dict(map="ep2_outland_07", mode="960m", width=1920, height=1080, fov_desired=90, steps=entries)
        route = prepare_route((HERE / "meridian_convergence.txt").read_text(encoding="utf-8"), False, False, 4)
        log = ""
        for name, (step, angle) in CLIPS.items():
            entries[step - 1]["label"] = name
            for n in (0, 80):
                log += f"BENCH_{name} [tour-spin] step={step} sample={n} fps=60 yaw={angle:.6f}\n"
        validate_run(meta, log, route)
        for bad in (log.replace("sample=80", "sample=73"), log.replace("yaw=160", "yaw=161"),
                    log.replace("fps=60", "fps=30"), log.replace("step=3", "step=8")):
            with self.assertRaises(ValueError):
                validate_run(meta, bad, route)
        with self.assertRaises(ValueError):
            validate_run(meta, log, route.replace("r_deferred_motion_sway 0", "r_deferred_motion_sway 1"))

    def test_convergence_rejects_flicker_and_blur(self):
        from meridian_convergence import verify, REGIONS
        ok = {name: dict(delta=.26, detail=6, luma=132, flashes=0, jumps_pct=.29) for name in REGIONS}
        edge = dict(delta=.17, p999=8, peak=33, flashes=3)
        verify(dict(plain=ok, zero=ok, border=edge))
        for change in (dict(detail=5), dict(delta=.35), dict(luma=126), dict(flashes=48), dict(jumps_pct=.6)):
            with self.assertRaises(ValueError):
                verify(dict(plain=ok, zero={**ok, "base": {**ok["base"], **change}}, border=edge))
        for change in (dict(flashes=72), dict(delta=1.89), dict(peak=168), dict(p999=68)):
            with self.assertRaisesRegex(ValueError, "border"):
                verify(dict(plain=ok, zero=ok, border={**edge, **change}))

    def test_rotation_is_invariant_under_translation(self):
        try:
            from PIL import Image
        except ImportError:
            self.skipTest("Image checks require Pillow")
        from check_meridian import verify_rotation
        values = {f"{tag}{i}": Image.new("RGB", (10, 10), (r, 14, 0))
                  for i, r in enumerate((69, 69, 120, 147, 69, 112)) for tag in ("near", "far")}
        verify_rotation(values)
        for label, rgb in (("far0", (73, 11, 0)), ("near1", (0, 0, 0)), ("far5", (114, 19, 0))):
            with self.assertRaises(ValueError):
                verify_rotation({**values, label: Image.new("RGB", (10, 10), rgb)})

    def test_sheltered_surfaces_track_diffuse_light(self):
        from check_meridian import verify_shelter
        values = {}
        for key in ("gate23clear", "kiosk23clear", "booth23clear", "booth23rain", "booth13rain"):
            values[key + "ref"] = dict(face=1, black=95, stone=2)
            values[key + "fill"] = dict(face=6, black=16, stone=21)
        for key in ("flux23clear", "hall23clear", "arch23clear", "eaves23clear",
                    "eaves13rain", "eaves13clear", "booth13clear"):
            values[key + "ref"] = values[key + "fill"] = dict(face=30)
        verify_shelter(values)
        for label, change in (("booth23clearfill", dict(black=88)), ("booth23rainfill", dict(stone=100)),
                              ("booth13rainfill", dict(face=2)), ("gate23clearfill", dict(face=1)),
                              ("eaves13clearfill", dict(face=39)), ("hall23clearfill", dict(face=60))):
            with self.assertRaises(ValueError):
                verify_shelter({**values, label: {**values[label], **change}})

    def test_clock_cut_checks_daylight_and_silhouettes(self):
        from check_meridian import verify_clock_cut
        good = {mode + step: dict(wall=135 if step in ("day", "hold") else 39, pole=6, branches=18)
                for mode in ("base", "static", "nofilter", "fxaa")
                for step in ("night", "day", "hold", "dusk", "after", "end")}
        verify_clock_cut(good)
        for label, change in (("basehold", dict(wall=38)), ("basedusk", dict(pole=642)),
                              ("staticend", dict(branches=1600)), ("fxaaafter", dict(wall=80))):
            with self.assertRaises(ValueError):
                verify_clock_cut({**good, label: {**good[label], **change}})

    def test_puddles_require_support_at_the_receiver_height(self):
        from check_meridian import verify_steps
        m = {k: dict(top=4.0, near=27.0, flat=34.0) for k in ("full", "tight", "large", "widest", "smallest", "return")}
        m.update(cover=dict(top=100, flat=100), half=dict(flat=11.0))
        verify_steps(m)
        for invalid in (dict(full=dict(top=34, flat=34)), dict(half=dict(flat=34)),
                        dict(large=dict(top=0, flat=0)), dict(widest=dict(top=0, near=1, flat=34)),
                        dict(cover=dict(top=100, flat=41))):
            with self.assertRaises(ValueError):
                verify_steps({**m, **invalid})

    def test_rain_map_reacts_to_hidden_and_moving_cover(self):
        from check_meridian import verify_canopy
        left, right = [255, 0], [0, 255]
        good = dict(closed=left, shade=[0, 0], unshade=left, control=[0, 0], back=left, updates=15,
                    water=[48, 0], waterOpen=[0, 82], exposed=right, sheltered=left)
        good.update({f"open{i}": right for i in range(1, 6)})
        good.update({f"closed{i}": left for i in range(1, 5)})
        verify_canopy(good)
        for name, value in (("open1", left), ("closed1", right), ("waterOpen", [48, 0]),
                            ("control", left), ("shade", left), ("unshade", [0, 0]),
                            ("exposed", left), ("sheltered", right), ("updates", 420), ("updates", 1)):
            with self.subTest(name=name, value=value):
                with self.assertRaises(ValueError):
                    verify_canopy({**good, name: value})

    def test_only_exterior_openings_should_follow_prison_sky(self):
        from check_meridian import verify_prison
        plate = dict(Day=252, Night=41, Dusk=218, Back=42, Noon=251, nearDay=253)
        for lift, light in ((False, 43), (True, 249)):
            good = dict(plate, nearNight=light)
            verify_prison(good, lift)
            for change in (dict(Night=250), dict(Night=0), dict(Back=117), dict(Noon=11),
                           dict(nearNight=39 if lift else 240)):
                with self.assertRaises(ValueError):
                    verify_prison({**good, **change}, lift)

    def test_unlit_backdrops_follow_the_sky(self):
        from check_meridian import verify_backdrop
        for target, noon, night in (("tunnel", 248, 25), ("rubble", 85, 16)):
            good = dict(day=noon, noon=noon, night=night, back=night, dusk=21,
                        low=.15, high=.91, reference=32)
            verify_backdrop(good, target)
            for change in (dict(day=0, noon=0), dict(night=noon, back=noon), dict(night=0, back=0),
                           dict(low=.89), dict(noon=int(noon / 2)), dict(back=3), dict(dusk=noon)):
                with self.subTest(scene=target, change=change), self.assertRaises(ValueError):
                    verify_backdrop({**good, **change}, target)

    def test_rubble_cannot_be_brighter_than_the_nearby_ground(self):
        from check_meridian import verify_backdrop
        with self.assertRaisesRegex(ValueError, "adjacent terrain"):
            verify_backdrop(dict(day=85, noon=84, night=31, back=32, dusk=12,
                                 reference=8, low=.18, high=.96), "rubble")

    def test_window_energy_tracks_exterior_illumination(self):
        from check_meridian import verify_window_flux
        good = dict(dark=29, normal=31, bright=34, evening=28, rain=59, noon=70,
                    skylight=23, skylight_rain=49, skylight_day=81, machine=92,
                    machine_dim=91, machine_day=98)
        verify_window_flux(good)
        for key, value in (("rain", 115), ("dark", 31), ("normal", 68), ("machine", 42),
                           ("machine_dim", 44), ("skylight", 81), ("skylight_rain", 96)):
            with self.subTest(key=key), self.assertRaises(ValueError):
                verify_window_flux({**good, key: value})

    def test_upper_window_and_indirect_light(self):
        from check_meridian import verify_station_gi
        good = dict(gi=34, off=20, noon=170, dusk=115, back=35, lamp=61)
        verify_station_gi(good)
        for field, value in [('gi', 92), ('off', 33), ('noon', 40), ('dusk', 253), ('back', 91), ('lamp', 14)]:
            with self.assertRaises(ValueError):
                verify_station_gi({**good, field: value})

    def test_window_light_and_fixture(self):
        from check_meridian import verify_windows
        good = dict(lamps=32, panes=23, pane_day=185, pane_night=47, pane_blue=71, sun=82, rain=45,
                    night=15, diffuse=187, debugL=8, tubeD=155, tubeN=129, unlit=3, default=14, double=25)
        self.assertEqual(verify_windows(good), good)
        for field, value in [('panes', 0), ('lamps', 0), ('pane_night', 178), ('pane_blue', 47),
                             ('rain', 85), ('night', 42), ('tubeN', 54), ('diffuse', 3),
                             ('debugL', 170), ('double', 14), ('unlit', 14)]:
            with self.subTest(field=field), self.assertRaises(ValueError):
                verify_windows({**good, field: value})

    def test_material_response(self):
        from check_meridian import verify_fx, verify_glazing
        for folder in ("barrier", "smoke"):
            seq = steps((HERE / f"meridian_night_{folder}.txt").read_text())
            self.assertEqual(sum("r_deferred_light_response" in commands for _, commands in seq), 2)
            base = dict(start=14, end=18, day=32, gain=.4)
            verify_fx(base, folder)
            for bad in (dict(gain=1), dict(start=62, end=62) if folder == "barrier" else dict(start=-10)):
                with self.assertRaises(ValueError):
                    verify_fx({**base, **bad}, folder)
        for field, v in (("start", 1), ("end", 29), ("day", 5)):
            with self.assertRaises(ValueError):
                verify_fx({**base, field: v}, "barrier")
        verify_glazing(dict(N=27, D=127))
        for v in (dict(N=89, D=90), dict(N=60, D=100), dict(N=2, D=7)):
            with self.assertRaises(ValueError):
                verify_glazing(v)

    def test_storm_openings_and_relief(self):
        from check_meridian import verify_storm
        good = {f'b{i}': (.001, 24) for i in range(8)}
        good.update(partlycloudy=(.28, 31), cumulus=(.23, 32))
        self.assertEqual(verify_storm(good)['phases'], 8)
        for label, value in [('b3', (.08, 25)), ('b7', (0, 3)), ('cumulus', (.01, 19))]:
            with self.subTest(label=label), self.assertRaises(ValueError):
                verify_storm({**good, label: value})

    def test_station_banks_and_pose(self):
        study = steps((HERE / 'meridian_storm_banks.txt').read_text(encoding='utf-8'))
        self.assertIn('r_weather_cloud_wind_scale 0', study[0][1])
        self.assertEqual(len({s.split('cl_weather_cloud_phase ')[1].split(';')[0]
                              for _, s in study[1:9]}), 8)
        self.assertTrue(all('setang ' in s and 'setpos ' in s for _, s in study[1:]))
        windows = steps((HERE / 'meridian_station_windows.txt').read_text(encoding='utf-8'))
        self.assertEqual(len({s.split(' 0;')[0] for _, s in windows[1:9]}), 1)
        self.assertIn('r_deferred_baked_debug 8', windows[14][1])

    def test_ravenholm_rejects_missing_light_and_false_roofs(self):
        from check_meridian import verify_ravenholm
        sample = dict(slope_dark_fraction=0, gate_day=75, gate_return=69, gate_rock=28,
                      gable_night=19, pool_night=154, pool_day=107, wall_night=33)
        log = "Deferred lights summary: point=2 spot=0 shadow=0 cookie=0"
        self.assertEqual(verify_ravenholm(sample, log), sample)
        for failure in [dict(slope_dark_fraction=.029), dict(gable_night=153), dict(pool_day=52),
                        dict(gate_day=13), dict(pool_night=37), dict(gate_return=22)]:
            with self.assertRaises(ValueError):
                verify_ravenholm({**sample, **failure}, log)
        with self.assertRaises(ValueError):
            verify_ravenholm(sample, log + "\n  spot pos=(-4915.9 529.7 -2963.0) rad=768.0")

    def test_ravenholm_exercises_mouth_shadow_and_ground(self):
        route = steps((HERE / 'meridian_ravenholm.txt').read_text(encoding='utf-8'))
        self.assertEqual(len(route), 13)
        self.assertEqual(sum('impulse 100' in line for _, line in route), 2)
        self.assertEqual(sum('cl_weather_tour_spin_speed' in line for _, line in route), 2)
        church = [6, 7, 8, 12]
        self.assertEqual(len({route[i][1].split(' 0;')[0] for i in church}), 1)
        self.assertIn('r_deferred_baked_debug 2', route[7][1])
        self.assertIn('r_deferred_baked_debug 0', route[8][1])
        self.assertIn('sv_timecycle_set_time 22.5', route[8][1])

    def test_shafts_reject_missing_light_and_dark_blocks(self):
        from check_meridian import verify_shafts
        route = steps((HERE / 'meridian_shafts.txt').read_text(encoding='utf-8'))
        self.assertEqual(len(route), 14)
        for n in (1, 3, 5, 7):
            before = route[n][1].split('echo')[0]
            after = route[n+1][1].split('echo')[0]
            self.assertIn('sunshafts_depth 0', before)
            self.assertEqual(before.replace('shafts_depth 0', 'shafts_depth 1'), after)
        sample = dict(low=90, medium=105, high=106, off=35, spatial=95, night=10,
                      foreground=23, mesh_peak=20, legacy_mesh_peak=80, mesh_min=70, mesh_median=79)
        self.assertEqual(verify_shafts(sample), sample)
        # Lower density at the same exposure and a local dropout at
        # high density must remain distinguishable.
        self.assertTrue(verify_shafts({**sample, "mesh_min": 35, "mesh_median": 44, "mesh_peak": 22}))
        for minimum, median, peak in ((4, 46, 49), (47, 75, 31), (48, 82, 25), (58, 75, 32)):
            with self.subTest(minimum=minimum, median=median, peak=peak), self.assertRaises(ValueError):
                verify_shafts({**sample, "mesh_min": minimum, "mesh_median": median, "mesh_peak": peak})
        for key, v in dict(low=40, high=42, off=80, night=70, foreground=68,
                           mesh_peak=58, mesh_min=26, spatial=28).items():
            with self.subTest(key=key), self.assertRaises(ValueError):
                verify_shafts({**sample, key: v})

    def test_sky_culling_does_not_switch_off_shafts(self):
        from check_meridian import verify_pitch
        route = steps((HERE / 'meridian_pitch.txt').read_text(encoding='utf-8'))
        self.assertEqual(len(route), 9)
        sample = {}
        for n, angle in enumerate((39, 43, 59, 82)):
            a, b = (route[2*n+i][1].split('echo')[0] for i in (1, 2))
            self.assertIn(f'setang {angle} 0 0', a)
            self.assertIn('sky_cull 1', a)
            self.assertEqual(a.replace('sky_cull 1', 'sky_cull 0'), b)
            sample[f'tilt{angle}_mean'] = .7
            sample[f'tilt{angle}_changed'] = .012
        self.assertEqual(verify_pitch(sample), sample)
        for change in (dict(tilt59_mean=4), dict(tilt43_changed=.18)):
            with self.assertRaises(ValueError):
                verify_pitch({**sample, **change})

    def test_last_overlay_batch_survives_material_reload(self):
        from check_meridian import verify_overlay
        route = steps((HERE / "meridian_overlays.txt").read_text(encoding="utf-8"))
        self.assertEqual(sum("mat_reloadallmaterials" in cmd for _, cmd in route), 2)
        self.assertTrue(all("setang 13 72 0" in cmd for _, cmd in route))
        uv, base, dirt = (108, 137, 255), (95, 92, 83), (58, 55, 54)
        values = dict(overlay=uv, base=base, colour=dirt, reloaded=uv, colour2=dirt,
                      restored=uv, colour3=dirt)
        self.assertEqual(verify_overlay(values), values)
        for key in values:
            with self.assertRaises(ValueError):
                verify_overlay({**values, key: uv if key == "base" else base})

    def test_corridor_lightmaps_and_translucents(self):
        from check_meridian import verify_corridor
        route = steps((HERE / "meridian_corridor.txt").read_text(encoding="utf-8"))
        self.assertIn("r_novis 1", route[5][1])
        self.assertIn("r_frustumcullworld 0", route[5][1])
        self.assertIn("r_drawtranslucentworld 0", route[6][1])
        self.assertIn("r_novis 0", route[-1][1])
        self.assertTrue(all("setang 20 180 0" in cmd for _, cmd in route))
        m = dict(lit_left=61, lit_right=49, irradiance_left=160, irradiance_right=147,
                 all_leaves_left=58, all_leaves_right=46, back_left=61, back_right=49,
                 sky_pass_left=58, sky_pass_right=46, sky_visibility=1.5, baked_fraction=1)
        self.assertEqual(verify_corridor(m), m)
        for field, value in [("lit_right", 7), ("irradiance_right", 1), ("all_leaves_left", 12),
                             ("sky_visibility", 67), ("baked_fraction", .26), ("back_left", 100)]:
            with self.subTest(field=field), self.assertRaises(ValueError):
                verify_corridor({**m, field: value})

    def test_coast_tunnel_lighting(self):
        from check_meridian import verify_tunnels
        route = steps((HERE / 'meridian_coast_tunnels.txt').read_text(encoding='utf-8'))
        labels = ('spawn', 'access', 'rain', 'clear')
        for label in labels + ('out', 'vault', 'entrance'):
            self.assertEqual(sum('BENCH_' + label in cmd for _, cmd in route), 1)
        good = dict(daylight=210, far_exit=233, vault=[1, 5],
                    seams={key: [1, 2] for key in labels},
                    lines={key: [2, 1] for key in labels})
        self.assertEqual(verify_tunnels(good), good)
        for change in (dict(far_exit=0), dict(daylight=0), dict(vault=[27, 4]),
                       dict(seams={**good["seams"], "spawn": [24, 39]}),
                       dict(lines={**good["lines"], "clear": [75, 0]}),
                       dict(lines={**good["lines"], "rain": [1, 19]})):
            with self.subTest(change=change), self.assertRaises(ValueError):
                verify_tunnels({**good, **change})

    def test_coast_one_pixel_streaks(self):
        from check_meridian import measure_tunnels
        try:
            from PIL import Image
        except ImportError:
            self.skipTest("Image checks require Pillow")
        frames = {k: Image.new("RGB", (512, 288)) for k in
                  ("spawn", "access", "rain", "clear", "out", "vault", "entrance")}
        for x in range(100, 172):
            frames["clear"].putpixel((x, round(.95 * x - 73)), (71, 71, 71))
        for x in range(363, 475):
            frames["rain"].putpixel((x, round(-.316 * x + 214)), (23, 23, 23))
        frames["spawn"].putpixel((120, 40), (255, 255, 255))
        result = measure_tunnels(frames)
        self.assertEqual(result["lines"]["clear"], [71, 0])
        self.assertEqual(result["lines"]["rain"], [0, 23])
        self.assertEqual(result["lines"]["spawn"], [0, 0])

    def test_tunnel_uses_player_movement(self):
        route = steps((HERE / 'meridian_tunnel.txt').read_text(encoding='utf-8'))
        self.assertNotIn('noclip', route[0][1])
        self.assertEqual(sum('setpos ' in line for _, line in route), 1)
        self.assertEqual(sum('+forward' in line for _, line in route), 3)
        self.assertEqual(sum('-forward' in line for _, line in route), 3)
        self.assertTrue(all('setang ' in s for _, s in route))


if __name__ == "__main__":
    unittest.main()
