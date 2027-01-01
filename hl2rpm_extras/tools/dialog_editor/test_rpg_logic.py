"""Condition coverage shared by the Creation Kit preview and City 27."""
import unittest
from dlgedit import exporter, importer, kv, layout, logic, model, simulate, validate, world_export, world_import, worlddata
from pathlib import Path
import tempfile


class FactionReputation(unittest.TestCase):
    def test_local_and_global_conditions_are_independent(self):
        state = logic.SimState()
        project = model.Project()
        def score(**kw):
            return dict(type="rep", **kw)
        def can_pass(faction=""):
            return logic.eval_conds([score(faction=faction, op=">=", value=3)], state)
        logic.run_actions([score(faction="tenants", value=3)], state, project)
        self.assertTrue(can_pass("tenants"))
        self.assertFalse(can_pass("rail"))
        self.assertFalse(can_pass())
        logic.run_actions([score(value=5)], state, project)
        self.assertTrue(can_pass())
        self.assertFalse(can_pass("rail"))
        logic.run_actions([score(faction="rail", value=3), score(faction="tenants", value=-4)], state, project)
        self.assertTrue(can_pass("rail"))
        self.assertFalse(can_pass("tenants"))
        self.assertEqual(state.rep, 5)

    def test_limits_are_applied_on_each_change_like_the_server(self):
        state = logic.SimState()
        logic.run_actions([dict(type="rep", faction=tag, value=v)
                           for tag, v in (("rail", 120), ("rail", -3), ("watch", -220), ("watch", 1))],
                          state, model.Project())
        self.assertEqual(state.faction_rep, {"rail": 97, "watch": -99})
        self.assertEqual(state.rep, 0)


class LastingTrust(unittest.TestCase):
    def test_only_a_recorded_death_freezes_personal_standing(self):
        s = logic.SimState()
        s.dead.add("clerk")
        s.vars["trust.clerk"] = -75
        s.map = "adjoining_ward"
        changes = [dict(type="var", name=k, op="add", value=20)
                   for k in ("trust.clerk", "trust.away", "trust.Clerk", "tally.clerk")]
        logic.run_actions(changes, s)
        self.assertEqual(s.vars, {"trust.clerk": -75, "trust.away": 20, "tally.clerk": 20})


class ReturnedContainers(unittest.TestCase):
    def setUp(self):
        from dlgedit.rpgdata import ItemDef
        self.p = model.Project()
        self.glass = ItemDef(id="used_glass", base="generic", category="misc", stackable=True)
        self.dose = ItemDef(id="item_healthvial", category="aid", heal=10, return_item="used_glass")
        self.p.items = [self.dose, self.glass]

    def test_round_trip(self):
        from dlgedit import rpg_export
        self.assertFalse(validate.validate_logic(self.p))
        self.assertNotIn("return_item", self.glass.to_dict())
        self.assertEqual(self.dose.to_dict()["return_item"], "used_glass")
        with tempfile.TemporaryDirectory() as tmp:
            path = Path(tmp) / "scripts/rpg/items.txt"
            path.parent.mkdir(parents=True)
            path.write_text(kv.dumps(rpg_export.items_kv(self.p)), encoding="utf-8")
            copy = model.Project()
            rpg_export.import_rpg(copy, tmp, [])
            self.assertEqual(copy.item(self.dose.id).return_item, self.glass.id)
            self.assertFalse(copy.item(self.glass.id).return_item)

    def test_reject_invalid_payment(self):
        for obj, field, value in ((self.dose, "return_item", self.dose.id),
                                  (self.dose, "return_item", "missing"),
                                  (self.dose, "heal", 0), (self.dose, "category", "weapon"),
                                  (self.glass, "quest", True), (self.glass, "base", "currency"),
                                  (self.glass, "heal", 10)):
            old = getattr(obj, field)
            setattr(obj, field, value)
            self.assertIn("error", {p.severity for p in validate.validate_logic(self.p)}, (field, value))
            setattr(obj, field, old)


class ActorPosition(unittest.TestCase):
    def setUp(self):
        self.state = logic.SimState()
        self.goal = {"type": "npc_zone", "target": "worker", "name": "hall"}

    def test_player_only(self):
        self.state.zone = "hall"
        self.assertTrue(logic.eval_cond({"type": "zone", "name": "hall"}, self.state))
        self.assertFalse(logic.eval_cond(self.goal, self.state))
        self.assertTrue(logic.eval_cond(dict(self.goal, **{"not": True}), self.state))

    def test_guard_gesture_round_trip(self):
        guard = worlddata.Package("guard")
        self.assertNotIn("arrival_gesture", guard.to_dict())
        guard.arrival_gesture = "GestureButton"
        copy = worlddata.Package.from_dict(guard.to_dict())
        root = kv.KV("packages")
        world_export.package_kv(root, 0, copy)
        self.assertEqual(world_import.import_package(root.block("0")).arrival_gesture, "GestureButton")
        # Existing actbusy animations take precedence over the overlay.
        copy.anim = "BusyRead"
        world_export.package_kv(root, 1, copy)
        self.assertFalse(root.block("1").has("arrival_gesture"))
        copy.anim = ""
        copy.type = "sleep"
        world_export.package_kv(root, 2, copy)
        self.assertFalse(root.block("2").has("arrival_gesture"))

    def test_walk_through_is_not_a_stop(self):
        self.state.npc_zones.add(("worker", "hall"))
        goal = dict(self.goal, at_post=1.2)
        self.assertFalse(logic.eval_cond(goal, self.state))
        self.state.post_seconds["officer"] = 2.
        self.state.post_seconds["worker"] = 1.19
        self.assertFalse(logic.eval_cond(goal, self.state))
        self.state.post_seconds["worker"] = 1.2
        self.assertTrue(logic.eval_cond(goal, self.state))
        self.state.npc_zones.clear()
        self.assertFalse(logic.eval_cond(goal, self.state))

    def test_actor_matches_zone(self):
        self.state.npc_zones.update([("worker", "street"), ("officer", "hall")])
        self.assertFalse(logic.eval_cond(self.goal, self.state))
        self.state.npc_zones.add(("worker", "hall"))
        self.assertTrue(logic.eval_cond(self.goal, self.state))
        self.assertTrue(logic.eval_cond(dict(self.goal, target=""), self.state, "worker"))
        self.state.dead.add("worker")
        self.assertFalse(logic.eval_cond(self.goal, self.state))


class Deadlines(unittest.TestCase):
    def setUp(self):
        self.s = logic.SimState()
        self.mark = dict(type="deadline", name="van", value=6.)
        self.late = dict(type="expired", name="van")

    def test_rest_and_travel(self):
        s = self.s
        s.day, s.hour = 4, 22.
        self.assertFalse(logic.eval_cond(self.late, s))
        logic.run_actions([self.mark], s)
        self.assertEqual(s.vars["van"], 5*1440 + 360)
        s.map, s.day, s.hour = "kitchen", 5, 5+59/60
        self.assertFalse(logic.eval_cond(self.late, s))
        s.hour = 6.
        self.assertTrue(logic.eval_cond(self.late, s))
        s.day, s.hour = 6, .4
        self.assertTrue(logic.eval_cond(self.late, s))

    def test_issue_before_or_at_collection(self):
        for hour, due in ((5+59/60, 360), (6., 1800), (6.01, 1800)):
            self.s.hour = hour
            logic.run_actions([self.mark], self.s)
            self.assertEqual(self.s.vars["van"], due)
        logic.run_actions([dict(self.mark, value=0.)], self.s)
        self.assertEqual(self.s.vars["van"], 1440)
        logic.run_actions([dict(self.mark, value=6.5)], self.s)
        self.assertEqual(self.s.vars["van"], 390)

    def test_round_trip(self):
        p = model.Project()
        n = model.NPC("worker")
        p.npcs.append(n)
        a, b = model.Node(0), model.Node(1)
        a.actions = [dict(self.mark, value=6.25)]
        b.greeting = [self.late]
        n.nodes = [a, b]
        with tempfile.TemporaryDirectory() as folder:
            path = Path(folder) / "test.txt"
            path.write_text(exporter.Exporter(p).dialog_text(n), encoding="utf-8")
            loaded = importer.read_dialog(str(path), ["english"]).npc
            self.assertEqual(loaded.node(1).greeting, b.greeting)
            self.assertEqual(loaded.node(0).actions, a.actions)
        for value in (-1, 24., "wrong"):
            a.actions = [dict(self.mark, value=value)]
            self.assertTrue(any("задайте срок" in i.message for i in validate.validate(p, check_files=False)))


class VendorAccess(unittest.TestCase):
    def setUp(self):
        self.p = model.Project()
        self.npc = model.NPC("grocer")
        self.p.npcs.append(self.npc)
        self.npc.actor.vendor = dict(list="rpm_water:3", money=12)
        self.checks = [{"type": "flag", "name": "picket", "not": True}]

    def test_save_reload_and_export(self):
        old = world_export.npc_kv(self.p, self.npc)
        self.assertIsNone(old.block("vendor").block("conditions"))
        self.npc.actor.vendor["conditions"] = self.checks
        with tempfile.TemporaryDirectory() as folder:
            path = Path(folder) / "scripts/npcs/grocer.txt"
            path.parent.mkdir(parents=True)
            clone = model.NPC.from_dict(self.npc.to_dict())
            path.write_text(kv.dumps(world_export.npc_kv(self.p, clone)), encoding="utf-8")
            result = model.Project()
            world_import.import_world(result, folder, [])
        v = result.npc("grocer").actor.vendor
        self.assertEqual(v["conditions"], self.checks)
        self.assertEqual(int(v["money"]), 12)
        self.assertEqual(v["list"], "rpm_water:3")
        v["conditions"].append({"type": "missing_condition"})
        self.assertTrue(any(i.severity == "error" and "grocer" in i.message
                            for i in validate.validate_logic(result)))

    def test_checks_run_after_actions_even_for_an_unguarded_option(self):
        node = model.Node(0)
        self.npc.nodes.append(node)
        opt = model.Option()
        opt.text = {"english": "What is for sale?"}
        opt.trade = True
        node.options = [opt]
        node.end = False
        self.npc.actor.vendor["conditions"] = self.checks
        for close in (False, True):
            opt.actions = [dict(type="flag", name="picket", value=1)] if close else []
            sim = simulate.Simulator(self.p, self.npc, "english")
            self.assertEqual(sim.start().node_id, 0)
            self.assertIsNone(sim.choose(0))
            self.assertTrue(sim.spoken)
            self.assertEqual("торговля недоступна" in sim.events[-1], close)


class TravellingNPC(unittest.TestCase):
    def setUp(self):
        self.p = model.Project()
        self.actor = model.NPC("driver")
        self.p.npcs.append(self.actor)

    def test_single_map_npc_keeps_old_format(self):
        self.assertNotIn("shared_vitals", self.actor.actor.to_dict())
        self.assertNotIn("shared_vitals", kv.dumps(world_export.npc_kv(self.p, self.actor)))

    def test_witness_role_round_trip(self):
        self.assertNotIn("crime_role", self.actor.actor.to_dict())
        self.assertNotIn("crime_role", kv.dumps(world_export.npc_kv(self.p, self.actor)))
        for role in ("guard", "civilian"):
            self.actor.actor.crime_role = role
            clone = model.NPC.from_dict(self.actor.to_dict())
            self.assertEqual(clone.actor.crime_role, role)
            with tempfile.TemporaryDirectory() as folder:
                path = Path(folder) / "scripts" / "npcs" / "driver.txt"
                path.parent.mkdir(parents=True)
                path.write_text(kv.dumps(world_export.npc_kv(self.p, clone)), encoding="utf8")
                result = model.Project()
                world_import.import_world(result, folder, [])
            self.assertEqual(result.npc("driver").actor.crime_role, role)
        self.actor.actor.essential = True
        self.assertTrue(any("смертным" in i.message for i in validate.validate(self.p, check_files=False)))

    def test_named_actor_definition_round_trip(self):
        self.actor.actor.shared_vitals = True
        clone = model.NPC.from_dict(self.actor.to_dict())
        self.assertTrue(clone.actor.shared_vitals)
        with tempfile.TemporaryDirectory() as folder:
            path = Path(folder) / "scripts" / "npcs" / "driver.txt"
            path.parent.mkdir(parents=True)
            path.write_text(kv.dumps(world_export.npc_kv(self.p, clone)), encoding="utf8")
            result = model.Project()
            world_import.import_world(result, folder, [])
        self.assertTrue(result.npc("driver").actor.shared_vitals)

    def test_reject_two_active_copies_in_same_layer(self):
        self.actor.actor.shared_vitals = True
        layer = worlddata.MapLayer("street")
        self.p.maps["street"] = layer
        for i in (1, 2):
            r = worlddata.Ref(i, "npc")
            r.npc = "driver"
            layer.refs.append(r)
        self.assertTrue(any("общим здоровьем" in i.message for i in validate.validate(self.p, check_files=False)))


class PermanentFixture(unittest.TestCase):
    def test_bench_marker_is_explicit_and_permanent(self):
        p = model.Project()
        layer = worlddata.MapLayer("square")
        ref = worlddata.Ref(70, "marker", (-579,234,-42))
        ref.kind, ref.anim, ref.seat_h = "sit", "rpm_sit_chair", 16.
        layer.refs.append(ref)
        self.assertNotIn("add_to_saves", kv.dumps(world_export.layer_kv(p, layer)))
        ref.add_to_saves = True
        with self.assertRaises(ValueError):
            world_export.layer_kv(p, layer)
        ref.name = "rank"
        with tempfile.TemporaryDirectory() as folder:
            path = Path(folder) / "scripts" / "world" / "square.txt"
            path.parent.mkdir(parents=True)
            path.write_text(kv.dumps(world_export.layer_kv(p, layer)), encoding="utf8")
            result = model.Project()
            world_import.import_world(result, folder, [])
        marker, = result.maps["square"].refs
        self.assertEqual((marker.name,marker.kind,marker.seat_h,marker.add_to_saves),
                         ("rank","sit",16.,True))
        ref.conditions = [dict(type="flag",name="unlock")]
        with self.assertRaises(ValueError):
            world_export.layer_kv(p, layer)

    def test_new_container_round_trip(self):
        p = model.Project()
        layer = worlddata.MapLayer("street")
        ref = worlddata.Ref(41, "container")
        ref.name, ref.model = "parcel_case", "models/props_c17/briefcase001a.mdl"
        layer.refs.append(ref)
        self.assertNotIn("add_to_saves", ref.to_dict())
        self.assertNotIn("add_to_saves", kv.dumps(world_export.layer_kv(p, layer)))
        ref.add_to_saves = True
        self.assertTrue(worlddata.Ref.from_dict(ref.to_dict()).add_to_saves)
        with tempfile.TemporaryDirectory() as folder:
            path = Path(folder) / "scripts" / "world" / "street.txt"
            path.parent.mkdir(parents=True)
            path.write_text(kv.dumps(world_export.layer_kv(p, layer)), encoding="utf8")
            result = model.Project()
            world_import.import_world(result, folder, [])
        self.assertTrue(result.maps["street"].refs[0].add_to_saves)

    def test_reject_pickups_conditional_or_unnamed_placements(self):
        p = model.Project()
        layer = worlddata.MapLayer("street")
        ref = worlddata.Ref(42, "container")
        ref.add_to_saves = True
        layer.refs.append(ref)
        with self.assertRaises(ValueError):
            world_export.layer_kv(p, layer)
        ref.name = "book"
        ref.conditions = [dict(type="flag", name="earned")]
        with self.assertRaises(ValueError):
            world_export.layer_kv(p, layer)
        ref.conditions.clear()
        ref.type = "item"
        with self.assertRaises(ValueError):
            world_export.layer_kv(p, layer)


class MapSignal(unittest.TestCase):
    def setUp(self):
        self.project = model.Project()
        self.event = model.Event("energize")
        self.event.on = "signal"
        self.event.map = "yard"
        self.event.target = "contact"
        self.event.once = True
        self.event.conditions = [{"type": "flag", "name": "powered", "not": True}]
        self.event.actions = [{"type": "flag", "name": "powered", "value": 1}]
        self.project.events.append(self.event)

    def test_named_input_round_trip(self):
        with tempfile.TemporaryDirectory() as root:
            path = Path(root) / "scripts" / "rpg" / "events.txt"
            path.parent.mkdir(parents=True)
            path.write_text(kv.dumps(exporter.Exporter(self.project).events_kv()), encoding="utf-8")
            self.project.events.clear()
            world_import.import_rpg_logic(self.project, root, [])
        signal, = self.project.events
        self.assertEqual((signal.on, signal.target, signal.map, signal.once), ("signal", "contact", "yard", True))
        state = logic.SimState()
        self.assertTrue(logic.eval_conds(signal.conditions, state))
        logic.run_actions(signal.actions, state, self.project)
        self.assertFalse(logic.eval_conds(signal.conditions, state))

    def test_unaddressed_relay(self):
        self.assertFalse(any(i.severity == "error" for i in validate.validate_logic(self.project)))
        self.event.target = "   "
        errors = [i.message for i in validate.validate_logic(self.project) if i.severity == "error"]
        self.assertTrue(any("rpm_signal" in message for message in errors))


class UseConfirmation(unittest.TestCase):
    def setUp(self):
        self.project = model.Project()
        self.project.settings.languages = ["english", "russian"]
        self.project.settings.base_language = "english"
        self.event = model.Event("seal")
        self.event.on = "confirm_use"
        self.event.target = "deposit"
        self.event.prompt = {"english": "Use again to seal.", "russian": "Нажмите ещё раз, чтобы запечатать."}
        self.event.actions = [{"type": "flag", "name": "sealed", "value": 1}]
        self.project.events.append(self.event)

    def test_localized_event_round_trip(self):
        saved = model.Event.from_dict(self.event.to_dict())
        self.assertEqual(saved.prompt, self.event.prompt)
        with tempfile.TemporaryDirectory() as root:
            path = Path(root) / "scripts" / "rpg" / "events.txt"
            path.parent.mkdir(parents=True)
            path.write_text(kv.dumps(exporter.Exporter(self.project).events_kv()), encoding="utf-8")
            self.project.events.clear()
            world_import.import_rpg_logic(self.project, root, [])
        loaded, = self.project.events
        self.assertEqual(loaded.prompt, saved.prompt)
        self.assertEqual(loaded.target, "deposit")
        self.assertEqual(loaded.on, "confirm_use")
        self.assertEqual(loaded.actions, saved.actions)

    def test_missing_object_or_warning(self):
        for target, prompt in (("", "Post?"), ("slot", "   ")):
            self.event.target, self.event.prompt = target, {"english": prompt}
            issues = validate.validate(self.project, check_files=False)
            self.assertTrue(any("подтверждения" in i.message and i.severity == "error" for i in issues))


class Greetings(unittest.TestCase):
    def setUp(self):
        self.p = model.Project()
        self.n = model.NPC("porter")
        self.p.npcs.append(self.n)
        self.p.settings.languages = ["english"]
        self.p.settings.base_language = "english"
        self.n.returning.line = {"english": "Still here?"}
        self.n.returning.next = 0
        for k in [0, 4, 2]:
            node = model.Node(k)
            node.line = {"english": f"Line {k}"}
            node.end = True
            if k:
                node.greeting = [dict(type="flag", name=f"entry_{k}")]
            self.n.nodes.append(node)

    def test_round_trip(self):
        saved = model.NPC.from_dict(self.n.to_dict())
        self.assertEqual(saved.node(4).greeting, self.n.node(4).greeting)
        with tempfile.TemporaryDirectory() as folder:
            path = Path(folder) / "test.txt"
            path.write_text(exporter.Exporter(self.p).dialog_text(saved), encoding="utf-8")
            loaded = importer.read_dialog(str(path), ["english"]).npc
            self.assertEqual(loaded.node(2).greeting, saved.node(2).greeting)
            self.assertEqual(loaded.node(0).greeting, [])

    def test_greeting_priority(self):
        sim = simulate.Simulator(self.p, self.n, "english")
        self.assertEqual(sim.start().node_id, 0)
        sim.spoken = True
        self.assertEqual(sim.start().kind, "returning")
        sim.state.flags.add("entry_4")
        self.assertEqual(sim.start().node_id, 4)
        sim.state.flags.add("entry_2")
        self.assertEqual(sim.start().node_id, 2)

    def test_check_failure_edges(self):
        o = model.Option()
        o.text = {"english": "Is that your signature?"}
        o.check = {"skill": "speech", "value": 25}
        o.next, o.fail_next = 2, 4
        self.n.node(0).options = [o]
        self.n.node(0).end = False
        self.n.node(4).greeting = []
        self.assertEqual(layout.successors(self.n.node(0)), [2, 4])
        self.assertTrue(self.n.renumber_node(4, 9))
        self.assertEqual(o.fail_next, 9)
        self.n.remove_node(9)
        self.assertEqual(o.fail_next, -1)
        o.fail_next = 77
        self.assertTrue(any(x.severity == "error" and "#77" in x.message
                            for x in validate.validate(self.p, check_files=False)))


if __name__ == "__main__":
    unittest.main()
