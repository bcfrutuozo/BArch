"""agent/ambient.py: what a reading of the room's light means for the theme.

    python3 -m unittest discover -s agent/tests
"""
import sys
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
import ambient  # noqa: E402

LOW, HIGH = ambient.DAY
NLOW, NHIGH = ambient.NIGHT


class Pure(unittest.TestCase):
    def test_level_is_the_same_at_any_exposure(self):
        self.assertAlmostEqual(ambient.level(31.4, 312), ambient.level(47.0, 625), delta=2)
        self.assertEqual(ambient.level(15.0, 333), 0)

    def test_between_the_lines_nothing_changes(self):
        mid = (LOW + HIGH) / 2 - 1
        self.assertEqual(ambient.classify(mid, True, "light"), "light")
        self.assertEqual(ambient.classify(mid, True, "dark"), "dark")
        self.assertEqual(ambient.classify(mid, True, None), "dark")

    def test_night_takes_more_light(self):
        v = HIGH + 1
        self.assertLess(v, NHIGH)
        self.assertEqual(ambient.classify(v, True, "dark"), "light")
        self.assertEqual(ambient.classify(v, False, "dark"), "dark")
        self.assertEqual(ambient.classify(NHIGH + 1, False, "dark"), "light")

    def test_hours(self):
        self.assertEqual([ambient.is_day(h, 8, 18) for h in (7, 8, 17, 18)], [False, True, True, False])


class Decide(unittest.TestCase):
    def test_first_reading_decides(self):
        s, changed = ambient.decide({}, LOW - 1, True, 1000)
        self.assertEqual((s["room"], changed), ("dark", True))

    def test_two_in_a_row(self):
        s = {"room": "light", "at": 1000}
        s, changed = ambient.decide(s, LOW - 1, True, 1300)
        self.assertEqual((s["room"], s["count"], changed), ("light", 1, False))
        s, changed = ambient.decide(s, LOW - 1, True, 1600)
        self.assertEqual((s["room"], s["count"], changed), ("dark", 0, True))
        s, changed = ambient.decide(s, LOW - 1, True, 1900)
        self.assertFalse(changed)                       # a mode picked by hand is left alone

    def test_a_passing_cloud(self):
        s = {"room": "light", "at": 1000}
        s, _ = ambient.decide(s, LOW - 1, True, 1300)
        s, _ = ambient.decide(s, HIGH + 1, True, 1600)
        s, changed = ambient.decide(s, LOW - 1, True, 1900)
        self.assertEqual((s["room"], changed), ("light", False))

    def test_one_is_enough_after_a_pause_or_when_asked(self):
        s = {"room": "light", "at": 1000}
        self.assertTrue(ambient.decide(s, LOW - 1, True, 1000 + ambient.STALE_S)[1])
        self.assertTrue(ambient.decide(s, LOW - 1, True, 1001, at_once=True)[1])

    def test_black_after_a_dark_room_is_not_a_covered_lens(self):
        s = {"room": "dark", "at": 1000}
        self.assertTrue(ambient.still_dark(s, 1300))
        self.assertFalse(ambient.still_dark(s, 1000 + ambient.BLIND_S))
        self.assertFalse(ambient.still_dark({"room": "light", "at": 1000}, 1300))
        self.assertFalse(ambient.still_dark({}, 1300))


if __name__ == "__main__":
    unittest.main()
