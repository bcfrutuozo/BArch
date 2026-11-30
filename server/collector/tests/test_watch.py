import sys
import unittest
from pathlib import Path
from unittest import mock

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))

from barch_collector import watch  # noqa: E402
from barch_collector.service import DEFAULTS  # noqa: E402
from barch_collector.store import Store  # noqa: E402

T = 1_800_000_000          # on the five minutes
NAS_CONF = {"url": "https://nas.example.com", "key": "k"}
FW_CONF = {"sites": {"a": {"url": "https://a.example.com", "key": "k"}, "b": {"url": "https://b.example.com", "key": "k"}}}


def nas_ok(**kw):
    return {"reachable": True, "error": "", "cpu_pct": 5.0, "ram_pct": 40.0, "array": {"state": "STARTED", "pct": 50.0}, "disks": [],
            "containers": {"total": 1, "running": 1, "down": [], "updates": []}, "alerts": [], "problems": [], **kw}


def nas_bad(error="timed out"):
    return {"reachable": False, "error": error}


def fw_ok(**kw):
    return {"site": "a", "reachable": True, "auth": True, "error": "", "uptime": "1 day", "uptime_s": 86400, "cpu_pct": 3.0, "ram_pct": 20.0,
            "temp": None, "gateways": [], "interfaces": [], "ipsec": [], "clients": [], "clients_online": 0, "dnsbl": True, "log": ["line"],
            "ifnames": {}, "problems": [], **kw}


class Base(unittest.TestCase):
    def setUp(self):
        self.store = Store(":memory:")
        self.addCleanup(self.store.close)
        self.cfg = dict(DEFAULTS)
        for name, conf in (("nas", NAS_CONF), ("pfsense", FW_CONF)):
            p = mock.patch.object(getattr(watch, name), "load_conf", return_value=conf)
            p.start()
            self.addCleanup(p.stop)

    def names(self):
        return [e["event"] for e in reversed(self.store.events(T + 86400, 3 * 86400))]


class NasTest(Base):
    def make(self, *answers):
        self.calls = 0
        it = iter(answers)

        def collect(conf):
            self.calls += 1
            return next(it)
        return watch.Nas(self.cfg, self.store, collect, lambda conf: [])

    def test_outage_is_said_once_after_three_misses(self):
        n = self.make(nas_bad(), nas_bad(), nas_bad(), nas_bad(), nas_ok())
        t = T
        seen = []
        for _ in range(5):
            n.sample(t)
            seen.append(self.names())
            t += 30
        self.assertEqual(seen, [[], [], ["nas.down"], ["nas.down"], ["nas.down", "nas.up"]])

    def test_a_miss_is_retried_soon_then_on_the_clock(self):
        n = self.make(nas_bad(), nas_bad(), nas_bad(), nas_ok())
        n.sample(T + 1)
        self.assertEqual(n.next, T + 31)
        n.sample(T + 31)
        n.sample(T + 61)
        self.assertEqual(n.next, T + 300)
        n.sample(T + 300)
        self.assertEqual((n.next, n.error, n.fails), (T + 600, "", 0))

    def test_a_restart_repeats_nothing(self):
        n = self.make(nas_bad(), nas_bad(), nas_bad())
        for i in range(3):
            n.sample(T + 30 * i)
        again = self.make(nas_bad(), nas_bad(), nas_bad())
        for i in range(3, 6):
            again.sample(T + 30 * i)
        self.assertEqual(self.names(), ["nas.down"])

    def test_a_refused_key_waits_an_hour_even_after_a_restart(self):
        n = self.make(nas_bad("HTTP 401: the API key was refused"))
        n.sample(T)
        self.assertEqual((n.next, self.names()), (T + 3600, ["nas.auth"]))
        again = self.make(nas_ok())
        again.sample(T + 600)
        self.assertEqual((self.calls, again.next), (0, T + 3600))
        again.sample(T + 3600)
        self.assertEqual((self.calls, again.error), (1, ""))

    def test_metrics_and_snapshot(self):
        n = self.make(nas_ok())
        n.sample(T)
        self.assertEqual({m["metric"]: m["value"] for m in self.store.metrics("nas")}["nas.cpu.pct"], 5.0)
        self.assertEqual((n.at, n.snap["array"]["pct"]), (T, 50.0))


class FirewallTest(Base):
    def make(self, *answers):
        self.calls = 0
        it = iter(answers)

        def collect(*a):
            self.calls += 1
            return next(it)
        return watch.Firewall("a", self.cfg, self.store, collect)

    def test_refused_key(self):
        refused = {"reachable": False, "auth": False, "error": "HTTP 403"}
        f = self.make(refused)
        f.sample(T)
        self.assertEqual((f.next, self.names()), (T + 3600, ["fw.auth"]))
        again = self.make(refused, fw_ok())
        again.sample(T + 10)
        self.assertEqual(self.calls, 0)
        again.sample(T + 3600)
        self.assertEqual((self.calls, self.names()), (1, ["fw.auth"]))          # still refused: said once
        again.sample(T + 7200)
        self.assertEqual((self.calls, again.error), (2, ""))

    def test_down_and_back(self):
        bad = {"reachable": False, "auth": True, "error": "timed out"}
        f = self.make(bad, bad, bad, fw_ok())
        for i in range(4):
            f.sample(T + 30 * i)
        self.assertEqual(self.names(), ["fw.down", "fw.up"])

    def test_the_log_is_not_kept(self):
        f = self.make(fw_ok())
        f.sample(T)
        self.assertNotIn("log", f.snap)
        self.assertIn("fw.a.up", [m["metric"] for m in self.store.metrics("fw")])


class SamplerTest(Base):
    def test_one_failing_source_does_not_stop_the_others(self):
        s = watch.Sampler(self.cfg, self.store)
        s.sources()
        with mock.patch.object(s.nas, "sample", side_effect=RuntimeError("boom")), \
             mock.patch.object(s.firewalls["a"], "collect", return_value=fw_ok()), \
             mock.patch.object(s.firewalls["b"], "collect", return_value=fw_ok(site="b")):
            s.step(T)
        self.assertEqual((s.nas.error, s.firewalls["a"].at, s.firewalls["b"].at), ("RuntimeError: boom", T, T))

    def test_sites_follow_the_file(self):
        s = watch.Sampler(self.cfg, self.store)
        self.assertEqual(len(s.sources()), 3)
        with mock.patch.object(watch.pfsense, "load_conf", return_value=None):
            self.assertEqual(s.sources(), [s.nas])


if __name__ == "__main__":
    unittest.main()
