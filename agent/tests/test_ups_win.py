"""agent/ups_win.py: the UPS's registers as NUT's variables, and that nothing but a read can be sent to it."""
import sys
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
import ups  # noqa: E402
import ups_win  # noqa: E402

# read from the One Up Nitro 1400 on 2026-12-26
MAINS = bytes.fromhex("21000c6c000228ff4cc1c6761619 26fa0000018286 03d32900760a0a00e1")


def on(**regs):
    r = bytearray(MAINS)
    for a, x in regs.items():
        r[int(a[1:], 16) - 0x80] = x
    return ups_win.variables(bytes(r), 54)


class Registers(unittest.TestCase):
    def test_as_nut_says_it(self):
        v = ups_win.variables(MAINS, 54)
        self.assertEqual((v["ups.model"], v["ups.power.nominal"], v["battery.charge"], v["battery.voltage"], v["input.voltage"],
                          v["output.voltage"], v["output.current"], v["ups.load"], v["ups.temperature"], v["ups.status"]),
                         ("Easy 1400 TI", "1400", "100.0", "26.53", "125.1", "124.9", "4.54", "40.5", "38", "OL"))
        self.assertNotIn("ups.alarm", v)
        s = ups.summarize(v, {}, 1000.0)
        self.assertFalse(s["on_battery"] or s["charging"] or s["low"] or s["replace"] or s["overload"])

    def test_power_cut(self):
        s = ups.summarize(on(x90=0x48, x91=0x01, x87=128), {}, 1000.0)
        self.assertTrue(s["on_battery"] and s["low"])
        self.assertAlmostEqual(s["charge"], 50.2)

    def test_faults(self):
        v = on(x90=0x02, x91=0x4A)
        self.assertEqual((v["ups.status"], v["ups.alarm"]), ("OL OVER RB", "Overtemperature Inverter fault"))

    def test_not_a_known_ups(self):
        self.assertIsNone(on(x9A=99))
        self.assertIsNone(ups_win.variables(MAINS[:-1], 54))
        self.assertIsNone(ups_win.variables(MAINS, 0))


class ReadOnly(unittest.TestCase):
    def test_only_reads_can_be_sent(self):
        self.assertEqual(set(ups_win.READS), {ups_win.MAIN, ups_win.CALIB})
        for r in ups_win.READS.values():
            self.assertEqual((len(r), r[0], r[1], r[5]), (6, 0xAA, 0x04, sum(r[2:5]) & 0xFF))


if __name__ == "__main__":
    unittest.main()
