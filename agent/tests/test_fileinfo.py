"""agent/fileinfo.py: what the Properties window tells of a file.

    python3 -m unittest discover -s agent/tests
"""
import os
import sys
import tempfile
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
import fileinfo  # noqa: E402

FRAG = """Filesystem type is: 9123683e
File size of x is 7074224 (1728 blocks of 4096 bytes)
 ext:     logical_offset:        physical_offset: length:   expected: flags:
   0:        0..      31:   11249105..  11249136:     32:             encoded,shared
   1:       32..      63:   11249123..  11249154:     32:   11249137: encoded
   2:       64..     127:   11249200..  11249263:     64:   11249155: last,eof
x: 3 extents found
"""
MOUNTS = """36 1 0:31 /@ / rw,noatime shared:1 - btrfs /dev/mapper/c rw,compress=zstd:1,subvol=/@
90 36 0:50 / /mnt/my\\040media ro - cifs //nas/media rw
"""


class Pure(unittest.TestCase):
    def test_size(self):
        self.assertEqual(fileinfo.size(12), "12 bytes")
        self.assertEqual(fileinfo.size(20226942065), "20.2 GB  (20,226,942,065 bytes)")

    def test_permissions(self):
        p = fileinfo.permissions(0o104750)
        self.assertEqual((p["text"], p["octal"]), ("-rwsr-x---", "4750"))
        self.assertEqual([(w["read"], w["write"], w["run"]) for w in p["who"]], [(True, True, True), (True, False, True), (False, False, False)])
        self.assertEqual(len(p["special"]), 1)
        self.assertEqual(fileinfo.permissions(0o100644)["special"], [])

    def test_extents(self):
        self.assertEqual(fileinfo.extents(FRAG), {"count": 3, "blocks": 128, "compressed": 64, "shared": 32})
        self.assertIsNone(fileinfo.extents(""))
        self.assertEqual([fileinfo.share(*x) for x in ((0, 9), (9, 9), (1, 1000), (999, 1000))], ["none", "all of it", "1 %", "99 %"])

    def test_mounts(self):
        self.assertEqual(fileinfo.mount_of(MOUNTS, "/")[4], "/@")
        self.assertIn("ro", fileinfo.mount_of(MOUNTS, "/mnt/my media")[3])
        self.assertIsNone(fileinfo.mount_of(MOUNTS, "/mnt"))


@unittest.skipIf(os.name == "nt", "links and inodes as Linux has them")
class Real(unittest.TestCase):
    def setUp(self):
        self.tmp = Path(tempfile.mkdtemp())
        (self.tmp / "in").mkdir()
        (self.tmp / "in" / "a").write_bytes(b"x" * 1000)
        os.link(self.tmp / "in" / "a", self.tmp / "same")
        os.symlink("nowhere", self.tmp / "broken")

    def rows(self, path):
        return {k: v for s in fileinfo.show(str(path))["sections"] for k, v in s["rows"]}

    def test_total(self):
        t = fileinfo.total(str(self.tmp))
        self.assertEqual((t["files"], t["folders"], t["bytes"] - len("nowhere")), (3, 1, 1000))

    def test_show(self):
        r = self.rows(self.tmp / "same")
        self.assertIn("2 names", r["Inode"])
        self.assertIn("1,000 bytes", r["Size"])
        self.assertIn("today", r["Modified"])
        self.assertIn("broken", self.rows(self.tmp / "broken")["Points to"])
        self.assertTrue(fileinfo.show(str(self.tmp))["folder"])


if __name__ == "__main__":
    unittest.main()
