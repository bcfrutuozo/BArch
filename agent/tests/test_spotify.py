"""agent/spotify.py: what is taken from Spotify's answer.

    python3 -m unittest discover -s agent/tests
"""
import sys
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
import spotify  # noqa: E402


class Pure(unittest.TestCase):
    def test_challenge(self):          # RFC 7636, appendix B
        self.assertEqual(spotify.challenge("dBjftJeZ4CVP-mB92K27uhbUJU1p1r_wW1gFWFOEjXk"), "E9Melhoa2OwvFrEMTJguCHaoeK1t8URWbuGJSstw-cM")

    def test_track(self):
        s = spotify.summary({"is_playing": True, "progress_ms": 1500, "device": {"name": "Phone"}, "item": {
            "name": "T", "duration_ms": 200000, "artists": [{"name": "A"}, {"name": "B"}],
            "album": {"name": "L", "images": [{"url": "s", "width": 64}, {"url": "b", "width": 640}]}}})
        self.assertEqual((s["title"], s["artist"], s["album"], s["cover"], s["at"], s["length"]), ("T", "A, B", "L", "b", 1.5, 200))

    def test_episode(self):
        s = spotify.summary({"item": {"name": "E", "show": {"name": "S", "images": [{"url": "x", "width": None}]}}})
        self.assertEqual((s["artist"], s["album"], s["cover"], s["playing"]), ("S", "S", "x", False))

    def test_nothing(self):
        self.assertIsNone(spotify.summary({}))
        self.assertIsNone(spotify.summary({"item": None, "is_playing": True}))


if __name__ == "__main__":
    unittest.main()
