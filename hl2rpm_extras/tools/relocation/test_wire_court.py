"""Close-fit and interaction checks for the railway telephone court."""
import re
import unittest

from architecture import District
from facades import Elevation
from forecourt import PLOTS, WALK
from foundry import PREFIX, files, path
import wire_court as court
from luggage import LINE_WORDS


class ExchangeCase(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.room = District()
        cls.wall = Elevation(cls.room, (*court.LOT, WALK), "south")
        court.exchange(cls.wall)
        cls.data = [dict(re.findall(r'"([^"]+)" "([^"]*)"', row)) for row in cls.room.entities]
        cls.targets = {e["targetname"]: e for e in cls.data if e.get("targetname")}

    def test_footprint_keeps_the_alley_and_stairs_clear(self):
        lot, = (p for p in PLOTS if p[0] == court.LOT)
        self.assertEqual((lot[1], lot[3]*lot[6], lot[7]), ("south", 740, 502))
        x,y = court.LOT
        for a,b,c,d,e,f in self.room._boxes:
            self.assertLessEqual(e, y+502)
            self.assertGreaterEqual(a, x+70)
            if c < WALK+90:
                self.assertGreaterEqual(b, y-25)
                self.assertLessEqual(d, x+748)
        for item in self.data:
            if item.get("classname") == "info_lighting":
                x,y,z = map(float, item["origin"].split())
                self.assertFalse(any(a<=x<=d and b<=y<=e and c<=z<=f
                                     for a,b,c,d,e,f in self.room._boxes), item)

    def test_two_sets_one_receiver_and_a_working_lever(self):
        phones = [item for item in self.data if item.get("model") == "models/"+court.CABINET+".mdl"]
        self.assertEqual(len(phones), 2)
        self.assertTrue(all(e["classname"] == "prop_static" and e["solid"] == "6" for e in phones))
        receiver = self.targets["sq_hook"]
        self.assertIn(receiver["origin"], [e["origin"] for e in phones])
        self.assertEqual(receiver["classname"], "prop_dynamic_override")
        lever = self.targets[court.LEVER]
        self.assertEqual(lever["model"], "models/props_mining/switch01.mdl")
        self.assertEqual((lever["DefaultAnim"], lever["HoldAnimation"]), ("idleUp", "1"))
        self.assertEqual(self.targets["sq_pair_click"]["message"], "buttons/lightswitch2.wav")
        for name in (court.PHONE, court.JACK):
            key = self.targets[name]
            self.assertEqual(key["classname"], "func_button")
            self.assertEqual(key["spawnflags"], "1025")
        for i, (_, _, line) in enumerate(LINE_WORDS):
            self.assertEqual(self.targets[f"sq_pair_word{i}"]["message"], line)

    def test_sill_finishes_do_not_wrap_across_the_visible_pier(self):
        from architecture import SIDES
        from railway import ASHLAR, STONE
        for origin in (-42, -48, 0, 128):
            for bottom, top in ((0,119), (25,109), (5,113), (26,109)):
                wall = Elevation(self.room, (0,0,origin), "east")
                shell = dict(zip(SIDES, wall.dado(bottom,top)))
                self.assertEqual(shell["top"], STONE)
                self.assertEqual(shell["north"], shell["east"])
                stone = shell["east"]
                self.assertEqual(stone.name, ASHLAR)
                end = (stone.sy-(origin+bottom)/stone.v) % 512
                self.assertAlmostEqual(end, 428)
                self.assertGreaterEqual(end-(top-bottom)/stone.v, 11.99)
        with self.assertRaises(ValueError):
            self.wall.dado(12, 230)

    def test_dressed_return_is_clear_of_the_vent_plinth(self):
        def extent(a, b, depth, low, high):
            return (*self.wall.p(a,depth,low), *self.wall.p(b,0,high))
        for detail in ((221,231,7,0,119), (231,550,7,0,25), (231,550,10,25,30)):
            self.assertIn(extent(*detail), self.room._boxes)
        u,v,w,x,y,z = extent(221,231,7,0,119)
        for a,b,c,d,e,f in self.room._boxes:
            if (a,b,c,d,e,f) != (u,v,w,x,y,z):
                self.assertTrue(a>=x or b>=y or c>=z or d<=u or e<=v or f<=w)

    def test_service_lock_sits_on_the_meeting_stiles(self):
        clamp, = (e for e in self.data if e.get("model") == "models/props_combine/combine_lock01.mdl")
        x,y,z = map(float,clamp["origin"].split())
        self.assertEqual((x,y,z), self.wall.p(165.5,-10,60))
        self.assertEqual(clamp["angles"], "0 180 0")
        # The thin upper plate reaches 1.23 HU back. Only the mounting
        # bracket should be buried in the door.
        self.assertGreater(court.LOT[1]+12-y, 1.23)
        self.assertLess(court.LOT[1]+12-y, 7)

    def test_only_the_hall_bays_repeat(self):
        for key, count in (("lights", 4), ("steps", 4), ("grille", 2),
                           ("shelter", 1), ("crown", 1), ("dial", 1)):
            model = "switch_"+key
            self.assertEqual(sum(e.get("model") == path(model) for e in self.data), count)
            self.assertIn(path(model), set(files([model])))
        for name in ("porcelain", "ferrule", "verdigris"):
            self.assertIn("materials/"+PREFIX+name+".vmt", set(files(["switch_shelter"])))


if __name__ == "__main__":
    unittest.main()
