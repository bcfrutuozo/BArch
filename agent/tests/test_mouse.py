"""agent/mouse.py: the Scimitar's replies as a battery level and mouse.json.

    python3 -m unittest discover -s agent/tests
"""
import sys
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
import mouse  # noqa: E402


class Pure(unittest.TestCase):
    def test_usage(self):
        self.assertEqual(mouse.usage(bytes.fromhex("0642ff0901a1")), mouse.USAGE)
        self.assertEqual(mouse.usage(bytes.fromhex("0642ff0902")), 0xFF420002)          # the events' collection
        self.assertEqual(mouse.usage(bytes.fromhex("05010902a1")), 0)                    # the pointer itself
        self.assertEqual(mouse.usage(b"\x06"), 0)

    def test_hid_id(self):
        self.assertEqual(mouse.hid_id("DRIVER=hid-generic\nHID_ID=0003:00001B1C:00002B00\nHID_NAME=x"), (0x1B1C, 0x2B00))
        self.assertIsNone(mouse.hid_id("HID_ID=garbage"))
        self.assertIsNone(mouse.hid_id(""))

    def test_paired(self):
        self.assertEqual(mouse.paired(bytes((0, 2, 0, 0b10))), 0x09)           # place 1: through the receiver
        self.assertEqual(mouse.paired(bytes((0, 2, 0, 0b1000))), 0x0B)
        self.assertEqual(mouse.paired(bytes((0, 2, 0, 0))), 0)                 # asleep
        self.assertEqual(mouse.paired(bytes((0, 2, 0, 1))), 0)                 # bit 0 is the receiver's own
        self.assertEqual(mouse.paired(b""), 0)

    def test_battery(self):
        self.assertEqual(mouse.battery(bytes((1, 2, 0)) + (735).to_bytes(2, "little")), 73)
        self.assertEqual(mouse.battery(bytes((1, 2, 0)) + (1000).to_bytes(2, "little")), 100)
        self.assertEqual(mouse.battery(bytes((1, 2, 0, 5))), -1)

    def test_state(self):
        # the keys control/src/machine/mousestate.h reads
        self.assertEqual(mouse.state("receiver", 64, now=1800000000.7), {"link": "receiver", "battery": 64, "at": 1800000000})
        self.assertEqual(mouse.state("asleep", now=1)["battery"], -1)
        self.assertIn("charging", mouse.text(mouse.state("cable", 40)))

    def test_only_reads(self):
        with self.assertRaises(mouse.MouseError):
            mouse.request(-1, 0x09, 0x03)          # the mode: a write's property, never asked here
        with self.assertRaises(mouse.MouseError):
            mouse.request(-1, 0x01, mouse.BATTERY)


if __name__ == "__main__":
    unittest.main()
