import sys
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))

from barch_collector.store import MAX_SERIES, Store, check_push, parse_range  # noqa: E402

NOW = 1_800_000_000


def body(**kw):
    return {"host": "pc", "system": "windows", "samples": [{"ts": NOW, "metrics": {"psu.out_w": 100}}], **kw}


class Check(unittest.TestCase):
    def check(self, b):
        return check_push(b, NOW, NOW - 86400)

    def test_number_and_average(self):
        _, _, rows, skipped = self.check(body(samples=[{"ts": NOW, "metrics": {"a": 2, "b": {"avg": 2.0, "min": 1, "max": 5, "n": 60}}}]))
        self.assertEqual(rows, [(NOW, {"a": (2.0, 2.0, 2.0, 1), "b": (2.0, 1.0, 5.0, 60)})])
        self.assertEqual(skipped, 0)

    def test_times_out_of_reach_are_left_out(self):
        s = [{"ts": t, "metrics": {"a": 1}} for t in (NOW - 90000, NOW, NOW + 3600)]
        _, _, rows, skipped = self.check(body(samples=s))
        self.assertEqual(([t for t, _ in rows], skipped), ([NOW], 2))

    def test_refused(self):
        bad = [[], None, body(host="nas"), body(host="fw"), body(host="PC"), body(host="a/b"), body(host=None), body(system="mac"),
               body(samples={}), body(samples=[1]), body(samples=[{"ts": "1", "metrics": {}}]), body(samples=[{"ts": True, "metrics": {}}])]
        for m in ({"A": 1}, {"a b": 1}, {"a" * 65: 1}, {"a": "1"}, {"a": True}, {"a": None}, {"a": float("nan")}, {"a": float("inf")}, {"a": 10**400},
                  {"a": {"avg": 1, "min": 2}}, {"a": {"avg": 1, "n": 0}}, {"a": {"avg": 1, "n": 1.5}}, {"a": {}}):
            bad.append(body(samples=[{"ts": NOW, "metrics": m}]))
        for b in bad:
            with self.assertRaises(ValueError, msg=str(b)[:100]):
                self.check(b)


class Samples(unittest.TestCase):
    def setUp(self):
        self.s = Store(":memory:")

    def tearDown(self):
        self.s.close()

    def test_the_same_sample_twice(self):
        rows = [(NOW, {"a": (1.0, 1.0, 1.0, 1)})]
        self.assertEqual(self.s.push("pc", "windows", rows), 1)
        self.assertEqual(self.s.push("pc", "windows", rows), 0)
        self.assertEqual(len(self.s.series("pc", "a", NOW, 3600)["points"]), 1)

    def test_both_systems_make_one_series(self):
        self.s.push("pc", "windows", [(NOW - 7200, {"a": (1.0, 1.0, 1.0, 1)})])
        self.s.push("pc", "linux", [(NOW, {"a": (3.0, 3.0, 3.0, 1)})])
        self.assertEqual([p["v"] for p in self.s.series("pc", "a", NOW + 1, 86400)["points"]], [1.0, 3.0])
        self.assertEqual([(x["system"], x["start"]) for x in self.s.spans(NOW, 86400)], [("windows", NOW - 7200), ("linux", NOW)])

    def test_spans(self):
        one = {"a": (1.0, 1.0, 1.0, 1)}
        self.s.push("pc", "windows", [(NOW + 60 * i, one) for i in range(5)])
        self.s.push("pc", "windows", [(NOW + 5000, one)])                     # it slept
        self.assertEqual([(x["start"], x["end"]) for x in self.s.spans(NOW + 5000, 86400)], [(NOW, NOW + 240), (NOW + 5000, NOW + 5000)])

    def test_a_quick_restart_is_three_spans(self):
        one = {"a": (1.0, 1.0, 1.0, 1)}
        for i, system in enumerate(("windows", "linux", "windows")):
            self.s.push("pc", system, [(NOW + 120 * i, one)])
        self.assertEqual([x["system"] for x in self.s.spans(NOW + 300, 86400)], ["windows", "linux", "windows"])

    def test_average_is_weighted_and_the_peak_kept(self):
        base = NOW // 3600 * 3600
        self.s.push("pc", "linux", [(base, {"a": (10.0, 0.0, 50.0, 1)}), (base + 60, {"a": (20.0, 20.0, 20.0, 3)})])
        p = self.s.series("pc", "a", base + 100, 366 * 86400, 10)["points"]
        self.assertEqual([(x["v"], x["min"], x["max"]) for x in p], [(17.5, 0.0, 50.0)])

    def test_too_many_metrics_write_nothing(self):
        with self.assertRaises(ValueError):
            self.s.push("pc", "linux", [(NOW, {f"m{i}": (1.0, 1.0, 1.0, 1) for i in range(MAX_SERIES + 1)})])
        self.assertEqual((self.s.status()["series"], self.s.status()["raw"], self.s.spans(NOW, 86400)), (0, 0, []))
        self.assertEqual(self.s.push("pc", "linux", [(NOW, {"m0": (1.0, 1.0, 1.0, 1)})]), 1)

    def test_record_is_all_or_nothing(self):
        with self.assertRaises(ValueError):
            self.s.record("nas", NOW, [("nas.up", 1.0), ("nas.bad", float("nan"))], [("nas.down", {})], {"nas": {"up": False}})
        self.assertEqual((self.s.status()["raw"], self.s.events(NOW, 3600), self.s.state("nas")), (0, [], {}))

    def test_events(self):
        self.s.record("nas", NOW - 10, [], [("nas.down", {"error": "Timeout"})])
        self.s.record("fw", NOW, [], [("fw.boot", {"site": "a"})])
        self.assertEqual([e["event"] for e in self.s.events(NOW, 3600)], ["fw.boot", "nas.down"])
        self.assertEqual([e["event"] for e in self.s.events(NOW, 3600, q="timeout")], ["nas.down"])
        self.assertEqual([e["event"] for e in self.s.events(NOW, 3600, source="fw")], ["fw.boot"])

    def test_metrics(self):
        self.s.record("nas", NOW - 300, [("nas.up", 0.0)])
        self.s.record("nas", NOW, [("nas.up", 1.0)])
        self.assertEqual(self.s.metrics(), [{"source": "nas", "metric": "nas.up", "ts": NOW, "value": 1.0}])
        self.assertEqual(self.s.metrics("fw"), [])


class Prune(unittest.TestCase):
    def test_an_hour_is_never_cut(self):
        s = Store(":memory:")
        hour = (NOW - 10 * 86400) // 3600 * 3600
        s.push("pc", "linux", [(hour + 60 * i, {"a": (float(i), float(i), float(i), 1)}) for i in range(60)])
        # the limit falls in the middle of the hour: it waits, whole
        s.prune(hour + 7 * 86400 + 1800, 7, 400, 180)
        self.assertEqual((s.status()["raw"], s.status()["hourly"]), (60, 0))
        self.assertEqual(s.prune(hour + 7 * 86400 + 3600, 7, 400, 180), 60)
        p = s.series("pc", "a", hour + 7 * 86400, 30 * 86400)["points"]
        self.assertEqual([(x["v"], x["min"], x["max"]) for x in p], [(29.5, 0.0, 59.0)])
        s.close()

    def test_a_late_sample_joins_its_hour(self):
        s = Store(":memory:")
        hour = (NOW - 10 * 86400) // 3600 * 3600
        s.push("pc", "linux", [(hour, {"a": (10.0, 10.0, 10.0, 3)})])
        s.prune(NOW, 7, 400, 180)
        s.push("pc", "linux", [(hour + 60, {"a": (20.0, 5.0, 40.0, 1)})])
        s.prune(NOW, 7, 400, 180)
        p = s.series("pc", "a", NOW, 30 * 86400)["points"]
        self.assertEqual([(x["v"], x["min"], x["max"]) for x in p], [(12.5, 5.0, 40.0)])
        s.close()

    def test_everything_expires(self):
        s = Store(":memory:")
        s.push("pc", "linux", [(NOW - 500 * 86400, {"a": (1.0, 1.0, 1.0, 1)})])
        s.record("nas", NOW - 500 * 86400, [], [("nas.down", {})])
        s.prune(NOW, 7, 400, 180)
        st = s.status()
        self.assertEqual((st["raw"], st["hourly"], st["events"], st["series"], s.spans(NOW, 600 * 86400)), (0, 0, 0, 0, []))
        self.assertEqual(s.push("pc", "linux", [(NOW, {"a": (1.0, 1.0, 1.0, 1)})]), 1)      # a forgotten series comes back
        s.close()


class Range(unittest.TestCase):
    def test_range(self):
        self.assertEqual([parse_range(x) for x in ("24h", "7d", "2w", "1y")], [86400, 7 * 86400, 14 * 86400, 366 * 86400])
        for bad in ("", "0d", "7", "d", "-1d", "7d; drop", "99999d"):
            with self.assertRaises(ValueError):
                parse_range(bad)


if __name__ == "__main__":
    unittest.main()
