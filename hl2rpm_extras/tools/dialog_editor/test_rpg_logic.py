"""Condition coverage shared by the Creation Kit preview and City 27."""
import unittest
from dlgedit import logic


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


if __name__ == "__main__":
    unittest.main()
