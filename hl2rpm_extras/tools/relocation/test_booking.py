"""Route contracts for the conversion of the west booking hall."""
import re
import unittest

from architecture import District
from foundry import path as casting
import hall
import rail_office
import square


def fixtures(m, suffix):
    for text in m.entities:
        record = dict(re.findall(r'"([^"]+)" "([^"]*)"', text))
        if record.get("model","").endswith(suffix+".mdl"):
            yield tuple(map(float, record["origin"].split())), record


class BookingOffice(unittest.TestCase):
    def test_original_and_converted_windows_agree_across_the_portal(self):
        for draw in (hall.allocation, square.hall_view):
            m = District()
            draw(m)
            self.assertTrue({"city27/rail/"+key for key in ("cash_1","bureau","cash_3")}
                            <= m.materials)
            self.assertFalse({"city27/rail/"+key for key in ("housing","closed","platform1")}
                             & m.materials)
            active = draw is hall.allocation
            centre = -832 if active else square.STEP+320
            self.assertEqual(len(list(fixtures(m, "file_press"))), int(active))
            for side, key in ((-50,"booking_cap"), (50,"booking_lamp")):
                p, = fixtures(m, "west_"+key)
                self.assertEqual(p[0], (469, centre+side, 0))
                self.assertEqual(p[1]["solid"], "6" if active else "0")
            rails = list(fixtures(m, "handrail_64decoration001a"))
            self.assertEqual(sorted(p for p,_ in rails),
                             [(505, centre-50, 19),(505, centre+50, 19)])
            # Both routes allow a standing player to use the centre window.
            for (_,y,_), rail in rails:
                self.assertEqual(rail["angles"], "0 90 0")
                self.assertGreater(abs(y-centre)-5, 2*16)
                if active:
                    self.assertGreater(abs(y-(-913))-5, 16)

    def test_old_exchange_is_glazed_only_between_the_stiles(self):
        m = District()
        rail_office.shutters(m,0)
        self.assertIn((560,105,42,561,167,108), m._boxes)
        self.assertIn("props/paperposter008a", m.materials)
        self.assertIn("city27/rail/shift_return", m.materials)
        for x,a,z,u,b,w in m._boxes:
            self.assertTrue(a>32 or b< -32, "shutter across window two")

    def test_security_and_square_use_the_mounted_control_plates(self):
        for kind, code in (("security","02"), ("plaza","03")):
            m = District()
            rail_office.control(m,0,137,kind)
            self.assertIn("props/sign_trainstation"+code,m.materials)

    def test_canopy_name_attaches_to_the_same_lip_indoors_and_out(self):
        for y in (hall.FRONT, square.STEP):
            m = District()
            hall.landing(m,y,view=y==hall.FRONT)
            self.assertIn(casting("booking_name"),m.props)
            point, = fixtures(m, "west_booking_name")
            self.assertEqual(point[0],(0,y-246,199))
            self.assertEqual(point[1]["solid"],"0")
            self.assertNotIn("city27/rail/west",m.materials)

    def test_pressed_cards_and_terminal_desk_are_separate(self):
        m = District()
        hall.records(m)
        desk, = fixtures(m, "controlroom_desk001a")
        screen, = fixtures(m, "monitor02")
        self.assertAlmostEqual(desk[0][2]+16.76,screen[0][2]-.17,delta=.1)
        self.assertGreater(desk[0][0]-20,700)
        self.assertEqual(desk[1]["solid"],"6")
        self.assertIn("props/paperposter002b",m.materials)
