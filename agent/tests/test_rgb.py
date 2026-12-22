"""agent/rgb.py: what each command changes in rgb.json.

    python3 -m unittest discover -s agent/tests
"""
import sys
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
import rgb  # noqa: E402

PAL = {"accent": "#BD93F9", "red": "#ff5555"}


class Pure(unittest.TestCase):
    def test_resolve(self):
        self.assertEqual(rgb.resolve("accent", PAL), "#bd93f9")
        self.assertEqual(rgb.resolve("00FF11", PAL), "#00ff11")
        self.assertIsNone(rgb.resolve("mauve", PAL))

    def test_changed(self):
        self.assertEqual(rgb.changed("off", [], PAL), {"enabled": False})
        self.assertEqual(rgb.changed("control", ["on"], PAL), {"control": True})
        self.assertEqual(rgb.changed("color", ["red"], PAL), {"color": "red", "base": "#ff5555", "enabled": True})
        self.assertEqual(rgb.changed("color", ["0000FF"], PAL)["color"], "#0000ff")
        self.assertEqual(rgb.changed("brightness", ["250"], PAL), {"brightness": 100})

    def test_refused(self):
        for cmd, args in (("color", ["mauve"]), ("effect", ["wave"]), ("control", []), ("brightness", ["-1"]), ("on", ["x"]), ("dance", [])):
            self.assertIsNone(rgb.changed(cmd, args, PAL), cmd)


if __name__ == "__main__":
    unittest.main()
