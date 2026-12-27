"""agent/track_cover.py: which album of the library a track of the phone is from.

    python3 -m unittest discover -s agent/tests
"""
import sys
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
import track_cover  # noqa: E402


def album(artist, name, *titles, cover="cover.jpg"):
    return {"folder": f"{artist}/{name}", "artist": artist, "album": name, "cover": cover, "tracks": [{"title": t} for t in titles]}


LIB = [album("Iron Maiden", "Powerslave", "Aces High"), album("Iron Maiden", "Powerslave [Remastered]", "Aces High"),
       album("Various Artists", "Judgment Night", "Fallin'"), album("Beyoncé", "4", "Countdown"), album("X", "Bare", "Y", cover="")]


class Find(unittest.TestCase):
    def test_find(self):
        f = track_cover.find
        self.assertEqual(f(LIB, "Iron Maiden", "Powerslave", "Aces High"), "Iron Maiden/Powerslave")
        self.assertEqual(f(LIB, "iron maiden", "Powerslave [Remastered]", "Aces High"), "Iron Maiden/Powerslave [Remastered]")
        self.assertEqual(f(LIB, "Iron Maiden", "Powerslave (2015 Remaster)", "?"), "Iron Maiden/Powerslave")
        self.assertEqual(f(LIB, "Teenage Fanclub", "Judgment Night", "Fallin'"), "Various Artists/Judgment Night")
        self.assertEqual(f(LIB, "Beyonce", "4", "Countdown"), "Beyoncé/4")

    def test_nothing(self):
        f = track_cover.find
        self.assertIsNone(f(LIB, "Someone", "Powerslave", "Another song"))          # the same name is not enough
        self.assertIsNone(f(LIB, "X", "Bare", "Y"))
        self.assertIsNone(f(LIB, "Iron Maiden", "", "Aces High"))

    def test_pick(self):
        p = track_cover.pick
        two = [("Daft Punk", "Random Access Memories (Drumless Edition)", "b"), ("Daft Punk", "Random Access Memories", "a")]
        self.assertEqual(p(two, "Daft Punk", "Random Access Memories"), "a")
        self.assertEqual(p([("JAY-Z & Kanye West", "Watch the Throne", "a")], "JAY-Z, Kanye West", "Watch the Throne"), "a")
        self.assertIsNone(p(two, "A Tribute Band", "Random Access Memories"))
        self.assertIsNone(p(two, "Daft Punk", "Discovery"))


if __name__ == "__main__":
    unittest.main()
