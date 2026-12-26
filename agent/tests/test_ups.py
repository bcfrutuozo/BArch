"""agent/ups.py: what NUT's driver says, as a snapshot, power cuts, metrics and events.

    python3 -m unittest discover -s agent/tests
"""
import sys
import time
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
import ups  # noqa: E402

# read from the One Up Nitro 1400 on 2026-12-26
DUMP = """SETINFO battery.charge "100.0"
SETINFO battery.voltage "26.80"
SETINFO input.voltage "123.0"
SETINFO output.current "5.16"
SETINFO output.voltage "122.7"
SETINFO ups.load "45.2"
SETINFO ups.mfr "Ragtech"
SETINFO ups.model "Easy 1400 TI"
SETINFO ups.power.nominal "1400"
SETINFO ups.realpower.nominal "980"
SETINFO ups.status "OL"
SETINFO ups.temperature "41"
"""


def snap(st=None, now=1000.0, **over):
    v = {}
    for line in DUMP.splitlines():
        ups.parse(line, v)
    v.update({k.replace("_", "."): x for k, x in over.items()})
    return ups.summarize(v, {} if st is None else st, now)


class Snapshot(unittest.TestCase):
    def test_on_mains(self):
        s = snap()
        self.assertEqual((s["charge"], s["mains_v"], s["battery_v"], s["load_va"], s["temp"]), (100, 123, 26.8, 633, 41))
        self.assertFalse(s["on_battery"] or s["charging"] or s["low"] or s["replace"] or s["overload"])

    def test_parse(self):
        v = {"ups.alarm": "x"}
        self.assertIsNone(ups.parse("DELINFO ups.alarm", v))
        self.assertEqual(v, {})
        self.assertIs(ups.parse("DATAOK", v), True)
        self.assertIs(ups.parse("DATASTALE", v), False)
        self.assertIsNone(ups.parse('SETINFO a "unfinished', v))
        self.assertEqual(v, {})

    def test_the_wobble_near_full_is_no_discharge(self):
        s = snap(battery_charge="99.6", ups_status="OL DISCHRG")
        self.assertFalse(s["on_battery"] or s["charging"])

    def test_charging_and_low(self):
        self.assertTrue(snap(battery_charge="60")["charging"])
        self.assertFalse(snap(battery_charge="15")["low"])                       # on mains it is only filling up
        self.assertTrue(snap(battery_charge="15", ups_status="OB DISCHRG")["low"])
        self.assertTrue(snap(battery_charge="70", ups_status="OB LB")["low"])

    def test_replace_needs_three_in_a_row(self):
        st = {}
        self.assertEqual([snap(st, ups_status=x)["replace"] for x in ("OL RB", "OL RB", "OL", "OL RB", "OL RB", "OL RB")],
                         [False, False, False, False, False, True])


class Cuts(unittest.TestCase):
    def test_one_cut(self):
        cuts = []
        self.assertFalse(ups.track(snap(now=10), cuts))
        self.assertTrue(ups.track(snap(now=20, ups_status="OB", battery_charge="98", battery_voltage="25"), cuts))
        self.assertFalse(ups.track(snap(now=80, ups_status="OB", battery_charge="61", battery_voltage="23.1", ups_load="70"), cuts))
        self.assertTrue(ups.track(snap(now=140, battery_charge="62"), cuts))
        self.assertFalse(ups.track(snap(now=150), cuts))
        self.assertEqual(cuts, [{"start": 20, "end": 140, "from_pct": 98, "to_pct": 61, "from_v": 25, "min_v": 23.1, "max_load_pct": 70}])


class Events(unittest.TestCase):
    def names(self, s, st, now=0.0):
        return [n for n, _ in ups.changes(s, st, now)]

    def test_a_cut(self):
        st = {}
        self.assertEqual(self.names(snap(), st), [])
        self.assertEqual(self.names(snap(now=100, ups_status="OB"), st), ["ups.battery"])
        self.assertEqual(self.names(snap(now=110, ups_status="OB"), st), [])
        self.assertEqual(self.names(snap(now=200, ups_status="OB LB", battery_charge="12"), st), ["ups.low"])
        name, data = ups.changes(snap(now=400, battery_charge="12"), st, 400)[0]
        self.assertEqual((name, data["seconds"]), ("ups.mains", 300))
        self.assertIn("5 min", data["text"])
        self.assertEqual(self.names(snap(now=410), st), [])

    def test_replace_and_alarm_said_once(self):
        st, c = {}, {"replace": 5}
        self.assertEqual(self.names(snap(c, ups_status="OL RB"), st), ["ups.replace"])
        self.assertEqual(self.names(snap(c, ups_status="OL RB"), st), [])
        self.assertEqual(self.names(snap(ups_status="OL OVER"), st), ["ups.alarm"])
        self.assertEqual(self.names(snap(ups_status="OL OVER"), st), [])

    def test_down_only_if_it_was_ever_here(self):
        st = {}
        self.assertEqual(self.names({"ok": False, "known": False, "error": "x"}, st), [])
        self.assertEqual(self.names({"ok": False, "known": True, "error": "x"}, st), ["ups.down"])
        self.assertEqual(self.names({"ok": False, "known": True, "error": "x"}, st), [])
        self.assertEqual(self.names(snap(), st), ["ups.up"])


class Rest(unittest.TestCase):
    def test_months(self):
        t = time.strptime("2026-12-26", "%Y-%m-%d")
        self.assertEqual(ups.months("2024-01", t), 35)
        self.assertIsNone(ups.months("2024-13", t))
        self.assertIsNone(ups.months("", t))

    def test_metrics(self):
        m = dict(ups.metrics(snap()))
        self.assertEqual((m["ups.charge"], m["ups.load.va"], m["ups.on_battery"]), (100, 633, 0))

    def test_what_is_urgent(self):
        a = snap()
        self.assertFalse(ups.urgent(a, {**a, "mains_v": 100}))
        self.assertTrue(ups.urgent(a, {**a, "on_battery": True}))
        self.assertTrue(ups.urgent(None, a))

    def test_text(self):
        self.assertIn("on mains", ups.text({**snap(), "cuts": [], "battery_months": 35, "battery_old": False}))
        self.assertIn("ON BATTERY", ups.text(snap(ups_status="OB")))


if __name__ == "__main__":
    unittest.main()
