import os
import sys
import unittest

sys.path.insert(0, os.path.join(os.path.dirname(__file__), ".."))
import cameras  # noqa: E402


class Links(unittest.TestCase):
    def test_protect_link_becomes_go2rtc(self):
        self.assertEqual(cameras.parse("back = rtsps://10.0.0.4:7441/AbC?enableSrtp\n"), [("back", "rtspx://10.0.0.4:7441/AbC")])

    def test_plain_rtsp_stays(self):
        self.assertEqual(cameras.parse("back=rtsp://10.0.0.4:7447/AbC"), [("back", "rtsp://10.0.0.4:7447/AbC")])

    def test_empty_ones_and_comments_are_left_out(self):
        self.assertEqual(cameras.parse("# a = b\n\nback = \n"), [])

    def test_mistakes_name_the_line_and_never_the_link(self):
        for text in ("back = http://x/secret", "back rtsps://x:1/secret", "Back = rtsps://x:1/secret", "a = \na = rtsps://x:1/secret"):
            with self.assertRaises(ValueError) as e:
                cameras.parse(text)
            self.assertIn("line", str(e.exception))
            self.assertNotIn("secret", str(e.exception))

    def test_the_settings_carry_no_link(self):
        found = cameras.parse("back = rtsps://10.0.0.4:7441/secret")
        self.assertNotIn("secret", cameras.config(found))
        self.assertIn("{FRIGATE_CAM_BACK}", cameras.config(found))
        self.assertEqual(cameras.env(found), "FRIGATE_CAM_BACK=rtspx://10.0.0.4:7441/secret\n")


if __name__ == "__main__":
    unittest.main()
