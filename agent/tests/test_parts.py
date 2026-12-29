"""agent/parts.py: a card that vanished from the machine.

    python3 -m unittest discover -s agent/tests
"""
import sys
import unittest
from collections import Counter
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
import parts  # noqa: E402

WIFI, SATA = "17cb:1107 0280", "1022:43f6 0106"
ALL = Counter({WIFI: 1, SATA: 2})
DAY = 86400


class Parts(unittest.TestCase):
    def test_missing_once_a_boot_and_back(self):
        st: dict = {}
        self.assertEqual(parts.changes(ALL, st, "a", 0), [])          # the first look only learns
        got = parts.changes(Counter({SATA: 2}), st, "b", 3 * DAY)
        self.assertEqual([(n, d["wifi"], d["kind"], d["days"]) for n, d in got], [("part.missing", "yes", "network", 3)])
        self.assertEqual(parts.changes(Counter({SATA: 2}), st, "b", 3 * DAY + 60), [])
        self.assertEqual(len(parts.changes(Counter({SATA: 2}), st, "c", 4 * DAY)), 1)
        self.assertEqual([n for n, _ in parts.changes(ALL, st, "d", 5 * DAY)], ["part.back"])
        self.assertEqual(parts.changes(ALL, st, "d", 5 * DAY + 60), [])

    def test_one_of_two_equal(self):
        st: dict = {}
        parts.changes(ALL, st, "a", 0)
        self.assertEqual([d["id"] for _, d in parts.changes(Counter({WIFI: 1, SATA: 1}), st, "b", DAY)], ["1022:43f6"])

    def test_taken_out_is_forgotten(self):
        st: dict = {}
        parts.changes(ALL, st, "a", 0)
        gone = Counter({SATA: 1})
        self.assertEqual(len(parts.changes(gone, st, "b", DAY)), 2)
        self.assertEqual(parts.changes(gone, st, "c", 20 * DAY), [])
        self.assertEqual(parts.changes(gone, st, "d", 21 * DAY), [])
        self.assertEqual(st["parts"], {SATA: {"n": 1, "seen": 21 * DAY, "said": ""}})


if __name__ == "__main__":
    unittest.main()
