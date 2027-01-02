import unittest

from meridian_sills import compare, validate_views


class SillTests(unittest.TestCase):
    def test_use_report_from_next_step(self):
        # A is still on screen when we ask the server to move to B.
        text = ("[tour-cut] step=6 frame=1\n"
                "setpos 0 -1069 66;setang 6 -90 0\n"
                "[tour-cut] step=7 frame=2\n"
                "setang 0 -90 0\nsetpos 0 -831 66;[tour-cut] step=8 frame=3")
        validate_views(text, "station", {"5": "clearA", "6": "clearB"})
        for invalid in (text.replace("-831", "-1069"), text.replace("66", "76"),
                        text.replace("setang 0", "setang 5"), text.split("step=7")[0]):
            with self.subTest(invalid=invalid), self.assertRaises(ValueError):
                validate_views(invalid, "station", {"5": "clearA", "6": "clearB"})

    @staticmethod
    def sample(mean, spread, control=54):
        return {tag: dict(mean=mean, spread=spread, control=control)
                for tag in ("clearA", "wetA", "returnA", "view0")}

    def test_transmitted_detail_requires_stable_opaque_area(self):
        old = self.sample(215, 18)
        self.assertFalse(compare("station", old, self.sample(116, 143)))
        for new in (old, self.sample(111, 8), self.sample(115, 120, 93)):
            self.assertTrue(compare("station", old, new))

    def test_darker_course_still_has_texture(self):
        old = self.sample(160, 49)
        normal = self.sample(96, 44)
        self.assertFalse(compare("square", old, normal))
        for new in (old, self.sample(0, 0), self.sample(100, 2)):
            self.assertTrue(compare("square", old, new))
        normal["view0"]["mean"] = 147
        self.assertTrue(compare("square", old, normal))


if __name__ == "__main__":
    unittest.main()
