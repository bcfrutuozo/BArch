"""The user's own wallpapers (tools/my_wallpapers.py) and their place in the catalog (tools/make_wallpapers.py)."""
import importlib.util
import os
import sys
import tempfile
import unittest

TOOLS = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "..", "tools")
sys.path.insert(0, TOOLS)
import make_wallpapers as made  # noqa: E402
import my_wallpapers as my  # noqa: E402


@unittest.skipUnless(importlib.util.find_spec("PIL"), "needs Pillow")
class MyWallpapers(unittest.TestCase):
    def setUp(self):
        self.tmp = tempfile.TemporaryDirectory()
        self.addCleanup(self.tmp.cleanup)
        self.before, made.MINE = made.MINE, self.tmp.name + "/kept"
        self.addCleanup(setattr, made, "MINE", self.before)

    def file(self, name, size=(1600, 900), **save):
        from PIL import Image
        path = f"{self.tmp.name}/{name}"
        Image.new("RGB", size, (200, 40, 40)).save(path, **save)
        return path

    def test_add_choose_remove(self):
        message, ids = my.add("night", [self.file("my_red-photo.png")])
        self.assertEqual(len(ids), 1)
        self.assertRegex(ids[0], r"^mine-[0-9a-f]{10}-night$")
        scene = made.catalog()["scenes"][-1]
        self.assertEqual((scene["label"], scene["side"], scene["mine"]), ("My red photo", "dark", True))
        self.assertEqual(my.add("night", [f"{self.tmp.name}/my_red-photo.png"])[1], ids)          # twice is once
        self.assertEqual(len(made.catalog()["scenes"]), 11)
        my.add("day", [f"{self.tmp.name}/my_red-photo.png"], "Red")
        self.assertEqual(made.catalog()["scenes"][-1]["label"], "Red")
        my.remove(ids[0])
        self.assertEqual(len(made.catalog()["scenes"]), 11)
        self.assertFalse(os.path.exists(f"{made.MINE}/{ids[0]}.jpg"))
        with self.assertRaises(my.Refused):
            my.remove("ember")

    def test_upright_and_nothing_of_the_camera(self):
        from PIL import Image
        exif = Image.Exif()
        exif[0x0112] = 6          # lying on its side
        exif[0x010F] = "Camera"
        ids = my.add("day", [self.file("a.jpg", exif=exif)])[1]
        with Image.open(f"{made.MINE}/{ids[0]}.jpg") as im:
            self.assertEqual(im.size, (900, 1600))
            self.assertFalse(dict(im.getexif()))

    def test_what_is_refused_does_not_stop_the_others(self):
        with open(f"{self.tmp.name}/no.jpg", "w") as f:
            f.write("text")
        with self.assertRaises(my.Refused) as e:
            my.add("day", [f"{self.tmp.name}/no.jpg", self.file("small.png", (300, 200)), self.file("good.png")])
        self.assertIn("no.jpg", str(e.exception))
        self.assertIn("too small", str(e.exception))
        self.assertEqual([s["label"] for s in made.own()["scenes"]], ["Good"])

    def test_turns(self):
        night = [s["id"] for s in made.catalog()["scenes"] if s["side"] == "dark"]
        for scene in night[1:]:
            my.turn(scene, False)
        self.assertEqual([s["id"] for s in made.catalog()["scenes"] if s["side"] == "dark" and s.get("turn", True)], night[:1])
        with self.assertRaises(my.Refused):          # the last one stays
            my.turn(night[0], False)
        my.turn(night[1], True)
        self.assertNotIn(night[1], made.own()["out"])
        with self.assertRaises(my.Refused):
            my.turn("nothing", False)


if __name__ == "__main__":
    unittest.main()
