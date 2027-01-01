"""Line up the public forms, both views through the street doors and the pipes."""
import math
import re
import unittest

from architecture import District
import foundry
import hall
import hall_desk as desk
import luggage
import square


def records(build):
    m = District()
    build(m)
    return [dict(re.findall(r'"(\w+)" "([^"]*)"', e)) for e in m.entities]


def pos(r):
    return tuple(map(float, r["origin"].split()))


class WaitingRoom(unittest.TestCase):

    def test_public_desk_has_two_readable_ends_and_one_collision_hull(self):
        inside, outside = records(hall.waiting), records(square.hall_view)
        prop = foundry.path(desk.DESK)
        for room, front, solid in ((inside, hall.FRONT, "6"), (outside, square.STEP, "0")):
            station, = (r for r in room if r.get("model") == prop)
            self.assertEqual(pos(station), (-168, front+316, 0))
            self.assertEqual(station["solid"], solid)
            self.assertEqual(station["classname"], "prop_static")
        self.assertTrue({"materials/models/city27/west_slips."+ext for ext in ("vtf","vmt")}
                        <= set(foundry.files([desk.DESK])))
        self.assertNotIn("materials/models/city27/west_slips.vtf",
                         set(foundry.files(["dial_hour"])))
        # The backrests stop 22 HU from the centre line of the desk.
        self.assertLess(desk.HALF, 22)
        bin_, = (r for r in inside if "trashcan_indoor001b" in r.get("model", ""))
        for end,key in ((1,"ws_routing"),(-1,"ws_blotter")):
            reader, = (r for r in inside if r.get("targetname") == key)
            self.assertFalse(any(r.get("targetname") == key for r in outside))
            self.assertTrue(reader["responsecontext"].startswith("rpm_document:"))
            self.assertEqual(reader["classname"], "func_button")
            a,b,c = desk.surface(end,0,desk.SLOPE/2,1.2)
            self.assertLess(math.dist((a-168,b-836,c),pos(reader)),2)
            foot = (-168,-836+end*(desk.REACH+31))
            self.assertGreater(math.dist(pos(bin_)[:2],foot),38)
            self.assertLess(math.dist((*foot,64),pos(reader)),58)

    def test_arrivals_uses_the_same_sockets_as_the_gallery(self):
        room = records(luggage.arrivals)
        body, = (r for r in room if "furnitureradiator001a" in r.get("model", ""))
        pipes, = (r for r in room if r.get("model") == foundry.path("heating_return"))
        self.assertEqual(pos(pipes),pos(body))
        self.assertEqual(body["angles"], "0 -90 0")
        self.assertEqual(body["solid"], "6")
        self.assertEqual(pipes["solid"], "0")
        _,y,z = pos(pipes)
        for dy,dz,wall,lo,hi in ((10,-13.69,412,0,9),(12,13.79,414,9,54)):
            self.assertEqual(y+dy,wall)
            self.assertTrue(lo+2 < z+dz < hi-2)


if __name__ == "__main__":
    unittest.main()
