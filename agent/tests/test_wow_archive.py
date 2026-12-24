import sys
import tempfile
import unittest
from pathlib import Path
from unittest import mock

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
import wow_archive  # noqa: E402

DAY = 86400


class Archive(unittest.TestCase):
    def test_only_old_ones_and_never_the_newest(self):
        self.assertEqual(wow_archive.ripe([("a", 0), ("b", 8 * DAY), ("c", 9 * DAY)], 10 * DAY), ["a"])
        self.assertEqual(wow_archive.ripe([("a", 0)], 100 * DAY), [])
        self.assertEqual(wow_archive.ripe([], 0), [])

    def test_there_and_back(self):
        with tempfile.TemporaryDirectory() as d:
            logs, text = Path(d), b"12/24/2026 20:30:00  UNIT_DIED,0,nil\r\n" * 5000
            log = logs / "WoWCombatLog-1.txt"
            log.write_bytes(text)
            at = log.stat().st_mtime_ns
            before, after = wow_archive.pack(log, logs / "Archive")
            self.assertEqual((before, log.exists()), (len(text), False))
            self.assertLess(after, before / 5)
            (one,) = wow_archive.found(logs)
            self.assertEqual((one["name"], one["packed"], one["at"]), ("WoWCombatLog-1.txt", True, at // 10**9))
            self.assertEqual(wow_archive.unpack("WoWCombatLog-1.txt", logs).read_bytes(), text)
            self.assertEqual(len(list((logs / "Archive").iterdir())), 2)
            wow_archive.tidy(logs / "Archive", at / 1e9 + 2 * DAY)
            self.assertEqual(len(list((logs / "Archive").iterdir())), 2)
            wow_archive.tidy(logs / "Archive", at / 1e9 + 4 * DAY)
            self.assertEqual([f.name for f in (logs / "Archive").iterdir()], ["WoWCombatLog-1.txt.zst"])

    def test_a_bad_copy_keeps_the_log(self):
        with tempfile.TemporaryDirectory() as d:
            log = Path(d) / "WoWCombatLog-1.txt"
            log.write_bytes(b"x" * 100)
            with mock.patch.object(wow_archive, "digest", return_value="other"), self.assertRaises(OSError):
                wow_archive.pack(log, Path(d) / "Archive")
            self.assertTrue(log.exists())
            self.assertEqual(list((Path(d) / "Archive").iterdir()), [])


if __name__ == "__main__":
    unittest.main()
