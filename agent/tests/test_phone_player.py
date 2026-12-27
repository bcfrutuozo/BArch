import sys
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent.parent))
import phone_player as pp  # noqa: E402

A, B = "/org/bluez/hci0/dev_02_00_00_00_00_01", "/org/bluez/hci0/dev_02_00_00_00_00_02"


def device(address, **more):
    return {pp.DEVICE: {"Address": address, "Alias": "Phone " + address[-1], "Icon": "phone", "Connected": True, **more}}


class Player(unittest.TestCase):
    def test_wanted(self):
        o = {A: device("02:00:00:00:00:01"), B: device("02:00:00:00:00:02")}
        self.assertEqual(pp.wanted(o, "02:00:00:00:00:01"), {B: "Phone 2"})
        self.assertEqual(pp.wanted({A: device("02:00:00:00:00:01", Connected=False)}, ""), {})
        self.assertEqual(pp.wanted({A: device("02:00:00:00:00:01", Icon="audio-headphones")}, ""), {})

    def test_indicators(self):
        names = '\r\n+CIND: ("call",(0,1)),("callsetup",(0-3)),("service",(0-1)),("signal",(0-5)),("roam",(0,1)),("battchg",(0-5)),("callheld",(0-2))\r\n\r\nOK\r\n'
        got = pp.indicators(names, "\r\n+CIND: 0,0,1,4,0,3,0\r\n\r\nOK\r\n", '\r\n+COPS: 0,0,"TIM"\r\n\r\nOK\r\n')
        self.assertEqual(got, {"battery": 3, "signal": 4, "service": 1, "call": 0, "operator": "TIM"})
        self.assertEqual(pp.indicators(names, "\r\nERROR\r\n", '+COPS: 0,0,""'), {})

    def test_held(self):
        o = {A: device("02:00:00:00:00:01", Trusted=False), B: device("02:00:00:00:00:02", Trusted=True)}
        self.assertEqual(pp.held(o, ""), {"02:00:00:00:00:01"})
        self.assertEqual(pp.held(o, "02:00:00:00:00:01"), set())

    def test_players(self):
        o = {A: device("02:00:00:00:00:01"), A + "/avrcp/player0": {pp.PLAYER: {}}, A + "/avrcp/player1": {pp.PLAYER: {}}}
        self.assertEqual(pp.players(o, A), A + "/avrcp/player0")
        o[A][pp.CONTROL] = {"Player": A + "/avrcp/player1"}
        self.assertEqual(pp.players(o, A), A + "/avrcp/player1")
        self.assertEqual(pp.players(o, B), "")

    def test_metadata(self):
        got = pp.metadata({"Title": "Song", "Artist": "Band", "Album": "", "Duration": 214505}, 3)
        self.assertEqual(got["mpris:length"], ("x", 214505000))
        self.assertEqual(got["xesam:artist"], ("as", ["Band"]))
        self.assertNotIn("xesam:album", got)
        self.assertNotIn("mpris:length", pp.metadata({"Title": "Radio", "Duration": 0xFFFFFFFF}, 1))
        self.assertEqual(pp.metadata({"Artist": "x"}, 1), {})


if __name__ == "__main__":
    unittest.main()
