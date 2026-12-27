"""agent/phone_seek.py: the skips that take the iPhone's song to a place.

    python3 -m unittest discover -s agent/tests
"""
import sys
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
from phone_seek import MOST, can, plan  # noqa: E402


def walk(pos, steps, length, forward=30, back=10):
    for s in steps:
        pos = pos + forward if s == "skip-forward" else max(0, pos - back)
        assert pos < length - 2, "past the end"
    return pos


class Plan(unittest.TestCase):
    def test_near(self):
        for pos in range(0, 270, 13):
            for target in range(0, 262, 7):
                steps = plan(pos, target, 272, 30, 10)
                self.assertLessEqual(len(steps), MOST)
                self.assertLessEqual(abs(walk(pos, steps, 272) - target), 12 if min(pos, target) < 30 or max(pos, target) > 235 else 5.7, (pos, target, steps))

    def test_still(self):
        self.assertEqual(plan(100, 103, 272, 30, 10), [])

    def test_end(self):
        self.assertNotIn("skip-forward", plan(250, 268, 272, 30, 10)[:1])          # 280 would be the next song

    def test_same_length(self):
        self.assertEqual(plan(60, 121, 300, 15, 15), ["skip-forward"] * 4)

    def test_can(self):
        def phone(app, *commands, duration=200):
            return {"player": {"name": app}, "track": {"duration": duration}, "supported_commands": list(commands)}
        self.assertTrue(can(phone("Plexamp", "skip-forward", "skip-backward"), False))
        self.assertFalse(can(phone("Plexamp", "next"), True))
        self.assertTrue(can(phone("Spotify", "next"), True))
        self.assertFalse(can(phone("Spotify", "next"), False))
        self.assertFalse(can(phone("Spotify", duration=None), True))


if __name__ == "__main__":
    unittest.main()
