"""bin/.local/lib/barch/whatsapp_page.py: which links leave WhatsApp's window, and its folder before a start.

    python3 -m unittest discover -s agent/tests
"""
import json
import sys
import tempfile
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[2] / "bin/.local/lib/barch"))
try:
    import whatsapp_page as page  # noqa: E402
except ImportError as e:        # Windows: no GLib
    raise unittest.SkipTest(str(e)) from e


class Links(unittest.TestCase):
    def test_external(self):
        for u in ("https://example.com/a?b=1", "http://wa.me/1", "https://web.whatsapp.com.example.com/"):
            self.assertTrue(page.external(u), u)
        for u in ("https://web.whatsapp.com/x", "about:blank", "", "file:///etc/passwd", "javascript:alert(1)", "https://", "http://[x"):
            self.assertFalse(page.external(u), u)

    def test_into(self):
        send = "https://web.whatsapp.com/send?phone=5511999999999&text=oi+%26+tchau"
        for u in ("whatsapp://send/?phone=5511999999999&text=oi%20%26%20tchau&type=phone_number&app_absent=0",
                  "https://wa.me/5511999999999?text=oi%20%26%20tchau",
                  "https://api.whatsapp.com/send/?phone=%2B55%2011%2099999-9999&text=oi+%26+tchau"):
            self.assertEqual(page.into(u), send, u)
        code = "A" * 22
        for u in (f"whatsapp://chat/?code={code}", f"https://chat.whatsapp.com/{code}"):
            self.assertEqual(page.into(u), f"https://web.whatsapp.com/accept?code={code}")
        for u in ("whatsapp://", "whatsapp://send", "whatsapp://settings/?x=1", "https://wa.me/message/ABCDEF", "https://chat.whatsapp.com/",
                  "https://example.com/send?phone=1", "whatsapp://chat/?code=../../x&y", "javascript:alert(1)", "https://[x"):
            self.assertIsNone(page.into(u), u)


class Folder(unittest.TestCase):
    def test_whose_process(self):
        flag = f"--user-data-dir={page.DATA}".encode()
        self.assertTrue(page.ours(b"/opt/brave\0" + flag + b"\0--x\0"))
        self.assertTrue(page.ours(b"/opt/brave --y " + flag))
        self.assertFalse(page.ours(b"/opt/brave --y"))
        self.assertFalse(page.ours(b"/opt/brave " + flag + b"-other --y"))

    def test_only_the_cache_goes(self):
        with tempfile.TemporaryDirectory() as d:
            old, page.DATA = page.DATA, Path(d) / "wa"
            try:
                page.prepare()
                prefs = page.DATA / "Default/Preferences"
                self.assertIn("https://web.whatsapp.com:443,*",
                              json.loads(prefs.read_text())["profile"]["content_settings"]["exceptions"]["notifications"])
                prefs.write_text("kept")
                for name in ("Cache/Cache_Data", "IndexedDB/x"):
                    (page.DATA / "Default" / name).mkdir(parents=True)
                page.prepare()
                self.assertEqual(prefs.read_text(), "kept")
                self.assertEqual(sorted(p.name for p in (page.DATA / "Default").iterdir()), ["IndexedDB", "Preferences"])
                self.assertEqual(page.running(), 0)
            finally:
                page.DATA = old


if __name__ == "__main__":
    unittest.main()
