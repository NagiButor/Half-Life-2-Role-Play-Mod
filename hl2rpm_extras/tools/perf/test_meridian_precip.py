import unittest

from meridian_precip import events, last_poll, cover, density, layers, surfaces, sightlines, spray_geometry, check_sight_camera, turning, mist_cover, canopy_edge


class WeatherLogTests(unittest.TestCase):
    def test_gate_lip(self):
        rows = {}
        for i, name in enumerate(("begin", "sky", "lip", "lookup", "surf", "floor",
                                  "walk", "scan", "side", "back", "day")):
            rows[name] = [("precip-probe", dict(
                x=-1856 + (i % 3 - 1) * 11, y=y, z=104, radius=4,
                direct=int(y > -392), open=int(y > -392), top=-4 if y > -392 else 152,
                frames=56, present=3 if y > -392 else 0)) for y in range(-354, -411, -8)]
        self.assertEqual(len(canopy_edge(rows)), 24)
        rows["sky"][4][1]["top"] = 152
        with self.assertRaisesRegex(ValueError, "edge disagrees"):
            canopy_edge(rows)
        rows["sky"][4][1]["top"] = -4
        rows["floor"][-1][1]["present"] = 1
        with self.assertRaisesRegex(ValueError, "sheltered"):
            canopy_edge(rows)

    def test_first_use_on_same_line(self):
        p = events("""setpos 1 2 3;BENCH_drizzle [precip-material] layer=hl2rpm_rain cached=0
[precip-layers] mask=15
[precip-live] layer=hl2rpm_rain cp3=0.267 active=360
[tour] step 1 "echo BENCH_bad": 111 fps
[precip-live] child=hl2rpm_rain_impact_04 active=121
[precip-timing] taken=433 overflow=0
""")
        self.assertEqual(list(p), ["drizzle"])
        self.assertEqual(p["drizzle"][0][1]["cached"], "0")
        info, live, time = last_poll(p["drizzle"])
        self.assertEqual(info["mask"], "15")
        self.assertEqual(live["rain"]["cp3"], "0.267")
        self.assertEqual(live["rain_impact_04"]["active"], "121")
        self.assertEqual(time["taken"], "433")

    def test_out_of_order_condebug(self):
        p = events("""BENCH_rain
[precip-layers] frame=121 mask=15
[precip-live] frame=121 layer=hl2rpm_snow active=25
[precip-live] frame=206 layer=hl2rpm_rain cp3=0.267 active=367
[precip-timing] frame=206 taken=843 overflow=0
[precip-layers] frame=206 mask=15
[precip-live] frame=206 child=hl2rpm_rain_impact_04 active=132
[precip-timing] frame=121 taken=0 overflow=0
""")
        info, live, time = last_poll(p["rain"])
        self.assertEqual(info["frame"], "206")
        self.assertEqual(set(live), {"rain", "rain_impact_04"})
        self.assertEqual(live["rain"]["active"], "367")
        self.assertEqual(time["taken"], "843")

    def test_emitter_was_removed_during_step(self):
        p = events("""BENCH_clear
[precip-layers] mask=15
[precip-live] layer=hl2rpm_rain cp3=0.12 active=190
[precip-timing] taken=30
[precip-layers] mask=15
""")
        self.assertEqual(last_poll(p["clear"]), ({"mask": "15"}, {}, {}))

    def test_settings(self):
        p = {}
        for k, v in (("auto", .8), ("steady", .8), ("lite", .4), ("medium", .8),
                     ("heavy", 1), ("original", 1), ("again", .8), ("storm", .624)):
            layer = "rain_storm" if k == "storm" else "rain"
            p[k] = [("precip-live", dict(layer=layer, cp3=str(v),
                                         active=str(round(v * 1300)), shader="DEFERRED_PCFRAIN"))]
        for k in ("stop", "simple", "disable", "stormoff", "out"):
            p[k] = []
        self.assertGreater(density(p)["medium"]["active"], density(p)["lite"]["active"])
        p["simple"] = p["auto"]
        with self.assertRaisesRegex(ValueError, "concurrent"):
            density(p)
        p["simple"] = []
        p["lite"] = p["heavy"]
        with self.assertRaisesRegex(ValueError, "quality"):
            density(p)

    def test_spray_must_follow_the_weather_material_path(self):
        # A high particle count alone also passes with an unlit legacy child.
        samples = {"drizzle": events("""BENCH_drizzle
[precip-layers] mask=15
[precip-live] layer=hl2rpm_rain cp3=0.267 active=360 shader=DEFERRED_PCFRAIN
[precip-live] child=hl2rpm_rain_impact_04 active=121 shader=Spritecard
[precip-timing] taken=433 overflow=0
""")["drizzle"]}
        with self.assertRaisesRegex(ValueError, "lighting bypassed"):
            layers(samples)

    def test_outer_mist_must_not_skip_the_atmosphere(self):
        samples = events("""BENCH_drizzle
[precip-layers] mask=15
[precip-live] layer=hl2rpm_rain cp3=0.267 active=360 shader=DEFERRED_PCFRAIN
[precip-live] child=hl2rpm_rain_impact_04 active=121 shader=DEFERRED_SPRITECARD
[precip-live] child=hl2rpm_rain_outer_mist active=2 shader=UnlitGeneric
[precip-timing] taken=433 overflow=0
""")
        with self.assertRaisesRegex(ValueError, "missing atmosphere on rain_outer_mist"):
            layers(samples)

    def test_mist_needs_real_samples_of_both_children(self):
        p = events("""BENCH_street0
[precip-live] child=hl2rpm_rain_storm_outer_mist active=8 shader=DEFERRED_UNLIT_FX
[precip-mist] name=hl2rpm_rain_storm_outer_mist live=5 below=2
[precip-mist] name=hl2rpm_rain_storm_outer_mist live=4 below=1
[precip-live] child=hl2rpm_rain_storm_impact_04b active=8 shader=DEFERRED_SPRITECARD
[precip-mist] name=hl2rpm_rain_storm_impact_04b live=6 below=0
[precip-mist] name=hl2rpm_rain_storm_impact_04b live=0 below=0
""")
        with self.assertRaisesRegex(ValueError, "no observations of rain_storm_impact_04b"):
            mist_cover(p)
        self.assertEqual(mist_cover(p, False)["street0"]["outer_mist"], dict(centres=4, below=1))
        p["street0"][-1][1]["live"] = "3"
        p["street1"] = p["street0"]
        with self.assertRaisesRegex(ValueError, "rain_storm_outer_mist crossed cover"):
            mist_cover(p)

    def test_sustained_drizzle_and_receding_storm(self):
        cases = dict(wait=(.25, .45, .45, 0), slow=(.25, .45, .45, 0), road=(.25, .45, .45, 0),
                     last=(.75, .85, .85, .18), lower=(1, 1, 1, .45), residual=(.25, .99, .45, .47),
                     dry=(0, .92, 0, .44), sunny=(0, .88, 0, .42))
        log = "".join(f"setpos 0 0 64;BENCH_{key}\n"
                      f"  rain {r} wet {w} (target {target}) puddles {p} wind 0.1\n"
                      "  precipitation rain PCF enabled 1 mesh active 0 ready 1 snow 0.00 ash 0.00\n"
                      f'[tour] step 9 "echo BENCH_{key}"\n'
                      for key, (r, w, target, p) in cases.items())
        self.assertEqual(surfaces(log, cases)["residual"]["pools"], .47)
        with self.assertRaisesRegex(ValueError, "flooded"):
            surfaces(log.replace("wet 0.45", "wet 0.9"), cases)
        with self.assertRaisesRegex(ValueError, "instantly"):
            surfaces(log.replace("puddles 0.47", "puddles 0"), cases)
        with self.assertRaisesRegex(ValueError, "wrong precipitation"):
            surfaces(log.replace("mesh active 0", "mesh active 1"), cases)

    def canopy(self):
        cases = {}
        for kind in ("ice", "wet"):
            for stage, n in (("exposed", 0), ("close", 131), ("closed", 146)):
                move = dict(x="56", y="0", z="204", covered=str(n), frames="146",
                            expired="35", through="0", diverted="12", free="0" if n else "72")
                cases[stage + kind] = [("precip-track", move)]
            for stage, opened in (("exposed", 1), ("steady", 0)):
                for y, ok in ((0, opened), (394, 1-opened)):
                    p = dict(y=str(y), open=str(ok), direct=str(ok), top="0" if ok else "204",
                             drops="48" if ok else "0", splashes="0")
                    cases.setdefault(stage + kind, []).append(("precip-probe", p))
        return cases

    def test_sight_camera(self):
        poses = [180] + [d for d in (180, 0, 0, 0, 22, 0, 0) for _ in range(2)] * 2
        log = "\n".join(f"setpos 0 0 64;setang -0.999756 {angle} 0" for angle in poses)
        check_sight_camera(log)
        bad = log.replace("setang -0.999756 0 ", "setang -13.996582 39.995728 ", 1)
        with self.assertRaisesRegex(ValueError, "Lost camera"):
            check_sight_camera(bad)

    def test_turning(self):
        labels = ("inside", "away", "reverse", "turn", "back", "measure")
        tour = {prefix + label: [
            ("precip-probe", dict(x="-172", drops="0", splashes="0")),
            ("precip-probe", dict(x="116", drops="8", splashes="0")),
            ("precip-live", dict(layer=layer, cp3=rate))]
            for prefix, layer, rate in (("r", "rain", "0.80"), ("s", "snow", "0.85"))
            for label in labels}
        self.assertEqual(len(turning(tour)), 12)
        tour["rreverse"][2][1]["cp3"] = "0"
        with self.assertRaisesRegex(ValueError, "stopped emitting"):
            turning(tour)

    def test_windows(self):
        tour = {}
        for mark, layer in (("r", "rain"), ("s", "snow")):
            for part in ("street", "open", "pane", "wall", "angle", "far", "near"):
                key = mark + part + "2"
                data = [("precip-layers", dict(mask="15", frame="18"))]
                if part != "wall":
                    data.append(("precip-live", dict(layer=layer, cp3="0.8", frame="18")))
                for x, sky, drops in ((-172, "0", 0), (116, "1", 12 if part != "wall" else 0)):
                    data.append(("precip-probe", dict(x=str(x), open=sky, direct=sky, drops=str(drops),
                                                        splashes="0", frames="120", present="120" if drops else "0")))
                tour[key] = data
        self.assertEqual(len(sightlines(tour)), 14)
        for mark in "rs":
            self.assertEqual(len(sightlines({k: v for k, v in tour.items() if k[0] == mark})), 7)
        with self.assertRaises(ValueError):
            sightlines({})
        tour["spane2"][1][1]["cp3"] = "0.2"
        with self.assertRaisesRegex(ValueError, "faded"):
            sightlines(tour)
        tour["spane2"][1][1]["cp3"] = "0.8"
        tour["sfar2"][-2][1]["drops"] = "1"
        with self.assertRaisesRegex(ValueError, "wet inside"):
            sightlines(tour)
        tour["sfar2"][-2][1]["drops"] = "0"
        tour["rangle2"][-1][1]["drops"] = "0"
        with self.assertRaisesRegex(ValueError, "no particles"):
            sightlines(tour)

    def test_spray_geometry(self):
        rows = [("precip-layers", dict(frame="10")), ("precip-spray", dict(frame="10", samples="100",
                 mean="3", peak="8", high="0", low="0", missed="0", rise="35"))]
        tour = {n: rows for n in ("front", "foot", "lite", "std", "level", "fixed", "walls", "timed", "after")}
        self.assertEqual(len(spray_geometry(tour)), 9)
        rows[1][1]["mean"] = "22"
        with self.assertRaisesRegex(ValueError, "detached"):
            spray_geometry(tour)
        rows[1][1]["mean"] = "4"
        rows[1][1]["samples"] = "0"
        with self.assertRaisesRegex(ValueError, "no live spray"):
            spray_geometry(tour)

    def test_cover(self):
        sample = self.canopy()
        self.assertEqual(cover(sample)["closewet"]["expired"], 35)
        sample["closewet"][0][1]["through"] = "1"
        with self.assertRaisesRegex(ValueError, "passed through"):
            cover(sample)

    def test_empty_or_stale_control(self):
        sample = self.canopy()
        sample["exposedice"][0][1]["free"] = "0"
        with self.assertRaisesRegex(ValueError, "no live"):
            cover(sample)
        sample = self.canopy()
        sample["steadyice"][0][1]["direct"] = "1"
        with self.assertRaisesRegex(ValueError, "stale"):
            cover(sample)
