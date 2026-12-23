import sys
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
import wow_place as p  # noqa: E402


class Place(unittest.TestCase):
    def test_linux(self):
        self.assertEqual(p.candidates({}, False), ["/games/Battle.net/World of Warcraft/_retail_"])

    def test_asked_wins(self):
        self.assertEqual(p.candidates({"BARCH_WOW_DIR": "/x"}, True, "C:\\y", ["D:/"]), ["/x"])

    def test_windows(self):
        got = p.candidates({}, True, "E:\\Battle.net\\World of Warcraft\\_retail_\\", ["C:/", "E:/"])
        self.assertEqual(got[0], "E:/Battle.net/World of Warcraft/_retail_")
        self.assertIn("C:/Program Files (x86)/World of Warcraft/_retail_", got)
        self.assertEqual(p.candidates({}, True, "C:\\Games\\World of Warcraft\\")[0], "C:/Games/World of Warcraft/_retail_")
        self.assertEqual(p.candidates({}, True), [])


if __name__ == "__main__":
    unittest.main()
