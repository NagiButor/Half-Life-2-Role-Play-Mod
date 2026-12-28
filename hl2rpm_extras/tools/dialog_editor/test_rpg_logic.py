"""Condition coverage shared by the Creation Kit preview and City 27."""
import unittest
from dlgedit import exporter, importer, layout, logic, model, simulate, validate
from pathlib import Path
import tempfile


class ActorPosition(unittest.TestCase):
    def setUp(self):
        self.state = logic.SimState()
        self.goal = {"type": "npc_zone", "target": "worker", "name": "hall"}

    def test_player_only(self):
        self.state.zone = "hall"
        self.assertTrue(logic.eval_cond({"type": "zone", "name": "hall"}, self.state))
        self.assertFalse(logic.eval_cond(self.goal, self.state))
        self.assertTrue(logic.eval_cond(dict(self.goal, **{"not": True}), self.state))

    def test_actor_matches_zone(self):
        self.state.npc_zones.update([("worker", "street"), ("officer", "hall")])
        self.assertFalse(logic.eval_cond(self.goal, self.state))
        self.state.npc_zones.add(("worker", "hall"))
        self.assertTrue(logic.eval_cond(self.goal, self.state))
        self.assertTrue(logic.eval_cond(dict(self.goal, target=""), self.state, "worker"))
        self.state.dead.add("worker")
        self.assertFalse(logic.eval_cond(self.goal, self.state))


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
