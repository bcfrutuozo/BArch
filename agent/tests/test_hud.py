"""agent/hud.py: MangoHud's settings while a game is open.

    python3 -m unittest discover -s agent/tests
"""
import os
import socket
import sys
import tempfile
import threading
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
import hud  # noqa: E402


class Pure(unittest.TestCase):
    def test_shown(self):
        self.assertTrue(hud.shown("fps\ncontrol=mangohud-%p\n"))
        self.assertFalse(hud.shown("# x\nno_display\nfps\n"))
        self.assertTrue(hud.shown("# no_display is how it hides\n"))

    def test_watches(self):
        info = "pos:\t0\nflags:\t00\ninotify wd:1 ino:1a2b sdev:2d mask:402 ignored_mask:0 fhandle-bytes:c\n"
        self.assertTrue(hud.watches(info, 0x1A2B))
        self.assertFalse(hud.watches(info, 0x1A2))
        self.assertFalse(hud.watches("pos:\t0\n", 0x1A2B))

    def test_socket_names(self):
        unix = ("Num RefCount Protocol Flags Type St Inode Path\n"
                "0: 2 0 10000 1 01 1 @mangohud-42\n0: 3 0 0 1 03 2 @mangohud-42\n0: 2 0 10000 1 01 3 /run/user/1000/bus\n")
        self.assertEqual(hud.socket_names(unix), ["mangohud-42"])

    def test_due(self):
        panels = {"a": None, "b": True, "c": False}
        self.assertEqual(hud.due(panels, True, False), ["a", "c"])
        self.assertEqual(hud.due(panels, False, False), ["b"])


class Files(unittest.TestCase):
    def setUp(self):
        self.dir = tempfile.TemporaryDirectory()
        self.home = os.environ["HOME"]
        os.environ["HOME"] = self.dir.name
        self.state = Path(self.dir.name)
        (self.state / "mangohud.want").write_text("fps\n")

    def tearDown(self):
        os.environ["HOME"] = self.home
        self.dir.cleanup()

    def test_write_keeps_the_file(self):
        h = hud.Hud(self.state)
        h.write()
        before = os.stat(h.conf)
        h.write()          # the same: not touched, for a write is what ends a game
        self.assertEqual(before.st_mtime_ns, os.stat(h.conf).st_mtime_ns)
        (self.state / "mangohud.want").write_text("fps\nno_display\n")
        h.write()
        self.assertEqual(before.st_ino, os.stat(h.conf).st_ino)
        self.assertFalse(hud.shown(h.conf.read_text()))


class Socket(unittest.TestCase):
    def serve(self, greets):
        name = f"mangohud-test-{os.getpid()}-{greets}"
        server = socket.socket(socket.AF_UNIX, socket.SOCK_STREAM)
        server.bind(hud.address(name))
        server.listen(1)
        self.addCleanup(server.close)
        got = []

        def run():
            c, _ = server.accept()
            c.sendall(b":MangoHudControlVersion=1;")
            got.append(c.recv(100))
            c.close()
        if greets:
            t = threading.Thread(target=run)
            t.start()
            self.addCleanup(t.join)
        return name, got

    def test_flip(self):
        name, got = self.serve(True)
        self.assertEqual(hud.flip(name), os.getpid())
        self.assertEqual(got, [b":hud;"])

    def test_no_answer(self):
        self.assertIsNone(hud.flip(self.serve(False)[0], 0.1))
        self.assertIsNone(hud.flip("mangohud-nobody", 0.1))


if __name__ == "__main__":
    unittest.main()
