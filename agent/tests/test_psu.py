"""agent/psu.py: the PSU's HID replies as a snapshot, metrics and events.

    python3 -m unittest discover -s agent/tests
"""
import os
import socket
import sys
import threading
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
import psu  # noqa: E402

# replies captured from an Ai1300TS (psutop's reference frames), from the register's data on
E0_IDLE = "16f034e014e002e002e002e002e002e002e000e000e000e000e000e000e02b086cea1e00001006d385caaac9"
C0 = "01c0e058e01414b4"


def w(x):
    """LINEAR11 with exponent -4 (amps, as the PSU sends them)."""
    return (int(round(x * 16)) | 0xE000).to_bytes(2, "little").hex()


def raw(c1=(0.125,) * 6, c2=(0,) * 6, status=(0, 0), flags=(), **over):
    sg = bytearray(42)
    sg[0], sg[21] = status
    fl = bytearray(18)
    for i in flags:
        fl[i] = 1
    e0 = E0_IDLE[:12] + "".join(map(w, c1)) + "".join(map(w, c2)) + E0_IDLE[60:]
    return {"model": "MPG Ai1300TS", "telemetry": e0.ljust(124, "0"), "safeguard": sg.hex(), "flags": fl.hex(), **over}


def snap(**kw):
    return psu.summarize(raw(**kw), now=0)


class Decode(unittest.TestCase):
    def test_reference_frame(self):
        s = psu.summarize({"telemetry": E0_IDLE}, now=0)
        self.assertEqual((s["out_w"], s["eff"], s["temp"], s["fan"]), (86, 77.5, 30, 0))
        self.assertEqual(s["amps"], {"12v": 5.5, "5v": 3.25, "3v3": 1.25})
        self.assertAlmostEqual(s["volts"]["12v"], 12.094, 3)
        self.assertEqual(s["connectors"][0]["pins"], [0.125] * 6)
        self.assertFalse(s["connectors"][1]["in_use"])
        self.assertAlmostEqual(s["in_w"], 111, 0)
        # the rails add up to the reported output
        self.assertAlmostEqual(sum(s["volts"][k] * s["amps"][k] for k in s["volts"]), s["out_w"], delta=2)

    def test_config(self):
        c = snap(config=C0)["config"]
        self.assertEqual(c, {"enabled": True, "wire_a": 12.0, "uneven_a": 5.5, "wire_s": 20, "uneven_s": 20, "cutoff_s": 180})
        self.assertIn("off", " ".join(snap(config="00" + C0[2:])["problems"]))

    def test_short_or_empty_is_an_error_not_zeros(self):
        for t in ("", E0_IDLE[:60], "00" * 44):
            with self.assertRaises(psu.PsuError):
                psu.summarize({"telemetry": t})

    def test_missing_status_replies_are_unknown(self):
        s = snap(safeguard="", flags="")
        self.assertEqual((s["connectors"][0]["safeguard"], s["flags"], s["problems"]), (None, [], []))


class Accept(unittest.TestCase):
    def test_foreign_busy_short(self):
        ok = bytes.fromhex("51e0" + E0_IDLE).ljust(64, b"\0")
        self.assertEqual(psu.accept(psu.TELEMETRY, ok)[:44].hex(), E0_IDLE)
        self.assertIsNone(psu.accept(psu.TELEMETRY, bytes.fromhex("51c1").ljust(64, b"\0")))
        for bad in ("51e0fe", "fa51fe01"):
            req = psu.TELEMETRY if bad.startswith("51") else psu.HANDSHAKE
            with self.assertRaises(psu.PsuError):
                psu.accept(req, bytes.fromhex(bad).ljust(64, b"\0"))
        with self.assertRaises(psu.PsuError):
            psu.accept(psu.TELEMETRY, ok[:20])
        # FE as the low byte of real data is not a refusal
        self.assertIsNotNone(psu.accept(psu.TELEMETRY, b"\x51\xe0\xfe" + ok[3:]))


class Requests(unittest.TestCase):
    def test_only_reads_and_the_handshake_exist(self):
        self.assertEqual(set(psu.REQUESTS), {(0xFA, 0x51), (0x51, 0xE0), (0x51, 0xC1), (0x51, 0xE1), (0x51, 0xC0)})
        for bad in ((0x50, 0xC0), (0x50, 0x41), (0x50, 0xF1), (0x51, 0x10)):
            with self.assertRaises(psu.PsuError):
                psu.request(-1, bad)

    def test_exchange_skips_stale_and_foreign_reports(self):
        a, b = socket.socketpair(socket.AF_UNIX, socket.SOCK_SEQPACKET)
        with a, b:
            b.send(bytes.fromhex("51e0" + "00" * 62))            # stale: another program's reply
            sent = []

            def device():
                sent.append(b.recv(100))
                b.send(bytes.fromhex("51c1").ljust(64, b"\0"))
                b.send(bytes.fromhex("51e0" + E0_IDLE).ljust(64, b"\0"))
            t = threading.Thread(target=device)
            t.start()
            data = psu.request(a.fileno(), psu.TELEMETRY)
            t.join()
        self.assertEqual(data[:44].hex(), E0_IDLE)
        self.assertEqual(sent, [bytes((0, 0x51, 0xE0)) + bytes(62)])

    def test_no_answer_is_an_error(self):
        a, b = socket.socketpair(socket.AF_UNIX, socket.SOCK_SEQPACKET)
        old, psu.REPLY_S = psu.REPLY_S, 0.02
        try:
            with a, b, self.assertRaises(psu.PsuError):
                psu.request(a.fileno(), psu.TELEMETRY)
        finally:
            psu.REPLY_S = old


class Metrics(unittest.TestCase):
    def test_names(self):
        m = dict(psu.metrics(snap(c1=(8, 8, 8, 8, 8, 8.5))))
        self.assertEqual((m["psu.out_w"], m["psu.c1.max"], m["psu.c1.p6"], m["psu.c1.spread"]), (86, 8.5, 8.5, 0.5))
        self.assertNotIn("psu.c2.max", m)

    def test_problems(self):
        self.assertEqual(snap(c1=(8,) * 6)["problems"], [])
        self.assertIn("wire 2", snap(c1=(8, 9.75, 8, 8, 8, 8))["problems"][0])
        self.assertIn("coolest", snap(c1=(5, 5, 5, 5, 5, 1.5))["problems"][0])
        self.assertEqual(snap(c1=(4, 0.1, 0.1, 0.1, 0.1, 0.1))["problems"], [])     # idle noise


class Changes(unittest.TestCase):
    def feed(self, *snaps):
        st: dict = {}
        return [[(n, d.get("reason") or d["what"]) for n, d in psu.changes(s, st)] for s in snaps]

    def test_normal_is_silent(self):
        self.assertEqual(self.feed(snap(), snap(c1=(8,) * 6), snap()), [[], [], []])

    def test_uneven_needs_two_samples_and_is_said_once(self):
        bad, ok = snap(c1=(6, 6, 6, 6, 6, 2)), snap(c1=(6,) * 6)
        self.assertEqual(self.feed(bad, ok, bad, bad, bad), [[], [], [], [("psu.pin", "uneven")], []])
        # idle does not re-arm it (the load is gone, not the bad contact); an even load does
        self.assertEqual(self.feed(bad, bad, snap(), bad, bad), [[], [("psu.pin", "uneven")], [], [], []])
        self.assertEqual(self.feed(bad, bad, ok, bad, bad)[-1], [("psu.pin", "uneven")])

    def test_over_and_alarm(self):
        self.assertEqual(self.feed(snap(c1=(9.75,) * 6), snap(c1=(9.75,) * 6))[1], [("psu.pin", "over")])
        self.assertEqual(self.feed(snap(c1=(11,) * 6), snap(c1=(11,) * 6))[1], [("psu.pin", "alarm")])

    def test_the_psus_own_alerts(self):
        st: dict = {}
        ev = psu.changes(snap(status=(2, 0)), st)
        self.assertEqual([n for n, _ in ev], ["psu.alert"])
        self.assertEqual(psu.changes(snap(status=(2, 0)), st), [])
        self.assertEqual(psu.changes(snap(status=(0, 0)), st), [])
        self.assertEqual([d["what"] for _, d in psu.changes(snap(flags=(17, 3)), st)], ["OCP connector 1 wire 1, fan failure"])
        self.assertEqual(psu.changes(snap(flags=(17, 3)), st), [])

    def test_state_survives_json(self):
        import json
        st: dict = {}
        bad = snap(c1=(6, 6, 6, 6, 6, 2))
        psu.changes(bad, st)
        st = json.loads(json.dumps(st))
        self.assertEqual(len(psu.changes(bad, st)), 1)


class Find(unittest.TestCase):
    def test_missing_device_is_a_clean_error(self):
        old, psu.find = psu.find, lambda: None
        try:
            with self.assertRaises(psu.PsuError):
                psu.read()
        finally:
            psu.find = old
        self.assertTrue(os.path.isabs(psu.LOCK))


if __name__ == "__main__":
    unittest.main()
