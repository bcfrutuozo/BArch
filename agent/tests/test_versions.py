"""agent/versions.py: which earlier versions of a file are told, and reading one back.

    python3 -m unittest discover -s agent/tests
"""
import os
import stat
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
import versions  # noqa: E402


class Pure(unittest.TestCase):
    def test_distinct(self):
        found = [("9", 300.7, 5), ("8", 200, 4), ("7", 200, 4), ("6", 100, 4)]
        self.assertEqual(versions.distinct(found, (300.2, 5)), [("7", 200, 4), ("6", 100, 4)])

    def test_git_log(self):
        self.assertEqual(versions.git_log("abc\x1f12\x1ffix: a | b\nbroken\n"), [("abc", 12, "fix: a | b")])

    def test_when(self):
        self.assertEqual(versions.when("1970-01-01T00:01:00.123456789Z"), 60)
        self.assertEqual(versions.when("1970-01-01T00:00:00-03:00"), 10800)
        self.assertEqual(versions.when("yesterday"), 0)

    def test_restic(self):
        data = [{"snapshot": "aa", "matches": [{"path": "/h/a", "mtime": "1970-01-01T00:01:00Z", "size": 3, "type": "file"}, {"path": "/x/h/a", "size": 1, "type": "file"}]}, {"snapshot": "bb"}]
        self.assertEqual(versions.restic_found(data, "/h/a"), [("aa", 60, 3)])
        self.assertEqual(versions.restic_found(None, "/h/a"), [])

    def test_names(self):
        self.assertEqual(versions.inside("C:\\Users\\me\\a.txt"), "/C/Users/me/a.txt")
        self.assertEqual(versions.inside("/home/me/a.txt"), "/home/me/a.txt")
        self.assertEqual(versions.literal("/h/a [1]*.txt"), "/h/a \\[1\\]\\*.txt")


class Real(unittest.TestCase):
    def setUp(self):
        self.tmp = Path(tempfile.mkdtemp()).resolve()
        self.cache, versions.CACHE = versions.CACHE, str(self.tmp / "cache")
        self.file = self.tmp / "d" / "note.txt"
        self.file.parent.mkdir()

    def tearDown(self):
        versions.CACHE = self.cache

    @unittest.skipIf(versions.WINDOWS, "Snapper's snapshots are Linux's")
    def test_snapshots(self):
        self.file.write_text("now")
        for n, text, t in (("1", "old", 100), ("2", "older one", 200), ("3", "older one", 200)):
            f = self.tmp / ".snapshots" / n / "snapshot" / "d" / "note.txt"
            f.parent.mkdir(parents=True)
            f.write_text(text)
            os.utime(f, (t, t))
        (self.tmp / ".snapshots" / "4").mkdir()
        got = versions.snapshots(str(self.file), (self.file.stat().st_mtime, 3))
        self.assertEqual([(v["id"], v["time"]) for v in got], [("2", 200), ("1", 100)])
        copy = Path(versions.get("snapshot", "1", str(self.file)))
        self.assertEqual(copy.read_text(), "old")
        self.assertEqual(copy.name, "note (snapshot 1).txt")
        self.assertFalse(copy.stat().st_mode & stat.S_IWUSR)
        self.assertEqual(self.file.read_text(), "now")
        with self.assertRaises(ValueError):
            versions.get("snapshot", "../1", str(self.file))
        with self.assertRaises(OSError):
            versions.get("snapshot", "9", str(self.file))

    def test_git(self):
        def git(*a):
            subprocess.run(["git", "-c", "user.name=t", "-c", "user.email=t@example.com", "-c", "commit.gpgsign=false", *a], cwd=self.file.parent, check=True, capture_output=True)
        git("init", "-q")
        for text in ("one", "two"):
            self.file.write_text(text)
            git("add", ".")
            git("commit", "-qm", "write " + text)
        got = versions.commits(str(self.file))
        self.assertEqual([v["what"] for v in got], ["write one"])          # the last one is what the file is
        self.assertEqual(Path(versions.get("git", got[0]["id"], str(self.file))).read_text(), "one")
        self.file.write_text("three")
        self.assertEqual(len(versions.commits(str(self.file))), 2)


if __name__ == "__main__":
    unittest.main()
