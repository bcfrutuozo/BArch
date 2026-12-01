"""agent/repo.py: what `scripts/update.sh check` says, as events.

    python3 -m unittest discover -s agent/tests
"""
import sys
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
import repo  # noqa: E402


def out(**over):
    d = {"branch": "main", "head": "abc1234", "behind": 0, "unpushed": 0, "unmerged": 0, "dirty": 0, "pending": 0, "text": "", "local": ""}
    return "".join(f"{k}={v}\n" for k, v in (d | over).items())


class Repo(unittest.TestCase):
    def test_same_version_says_nothing(self):
        self.assertEqual(repo.events(repo.parse(out())), [])

    def test_update(self):
        [(name, data)] = repo.events(repo.parse(out(behind=2, text="2 new commit(s): a=b")))
        self.assertEqual((name, data["behind"], data["text"]), ("repo.update", 2, "2 new commit(s): a=b"))

    def test_update_with_local_changes_is_one_event(self):
        [(name, data)] = repo.events(repo.parse(out(behind=1, dirty=3, text="x", local="3 file(s) not committed")))
        self.assertEqual((name, data["text"]), ("repo.update", "x. Only here: 3 file(s) not committed"))

    def test_local_only(self):
        [(name, data)] = repo.events(repo.parse(out(dirty=3, local="3 file(s) not committed")))
        self.assertEqual((name, data["text"]), ("repo.local", "3 file(s) not committed"))

    def test_incomplete_output(self):
        self.assertEqual(repo.parse("error=GitHub did not answer\n"), {})
        self.assertEqual(repo.parse(out(behind="")), {})


if __name__ == "__main__":
    unittest.main()
