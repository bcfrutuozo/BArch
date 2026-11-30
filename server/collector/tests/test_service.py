import json
import sys
import threading
import time
import unittest
import urllib.error
import urllib.request
from pathlib import Path
from types import SimpleNamespace

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))

from barch_collector.auth import require_token, token_ok  # noqa: E402
from barch_collector.service import DEFAULTS, MAX_BODY, Server, make_handler  # noqa: E402
from barch_collector.store import Store  # noqa: E402


def source(**kw):
    return SimpleNamespace(**{"at": 0, "error": "", "next": 0.0, "snap": {}, **kw})


class Http(unittest.TestCase):
    def setUp(self):
        self.store = Store(":memory:")
        self.asked = []
        s = SimpleNamespace(store=self.store, cfg={**DEFAULTS, "db": ":memory:"}, nas=source(snap={"host": "x"}),
                            firewalls={"a": source(error="timed out")}, now=lambda: self.asked.append(1))
        self.srv = Server(("127.0.0.1", 0), make_handler(s, "secret"))
        threading.Thread(target=self.srv.serve_forever, daemon=True).start()
        self.url = f"http://127.0.0.1:{self.srv.server_address[1]}"

    def tearDown(self):
        self.srv.shutdown()
        self.srv.server_close()
        self.store.close()

    def call(self, path, body=None, token="secret", headers=None):
        data = None if body is None else body if isinstance(body, bytes) else json.dumps(body).encode()
        req = urllib.request.Request(self.url + path, data=data, headers={**({"X-Barch-Token": token} if token else {}), **(headers or {})})
        try:
            with urllib.request.urlopen(req, timeout=5) as r:
                return r.status, json.loads(r.read())
        except urllib.error.HTTPError as e:
            return e.code, json.loads(e.read())

    def push(self, **kw):
        return self.call("/api/push", {"host": "pc", "system": "windows", "samples": [{"ts": int(time.time()) - 60, "metrics": {"psu.out_w": 300}}], **kw})

    def test_nothing_without_the_token(self):
        for path in ("/", "/api/status", "/api/metrics", "/api/snapshot/fw", "/api/status?token=secret"):
            self.assertEqual(self.call(path, token="")[0], 401, path)
        self.assertEqual(self.call("/api/status", token="wrong")[0], 401)
        self.assertEqual(self.call("/api/push", {}, token="")[0], 401)
        self.assertEqual(self.call("/api/restart", {}, token="wrong")[0], 401)

    def test_push_and_read_back(self):
        self.assertEqual(self.push(), (200, {"ok": True, "new": 1, "skipped": 0}))
        _, d = self.call("/api/series?source=pc&metric=psu.out_w&range=1h")
        self.assertEqual([p["v"] for p in d["points"]], [300.0])
        self.assertEqual(self.call("/api/hosts?range=1d")[1]["spans"][0]["system"], "windows")
        self.assertEqual(self.call("/api/metrics?source=pc")[1]["metrics"][0]["metric"], "psu.out_w")

    def test_bad_pushes(self):
        self.assertEqual(self.push(host="nas")[0], 400)
        self.assertEqual(self.call("/api/push", b"{")[0], 400)
        self.assertEqual(self.call("/api/push", b"\xff\xfe")[0], 400)
        self.assertEqual(self.call("/api/push", b"[" * 100000)[0], 400)
        self.assertEqual(self.store.status()["raw"], 0)

    def test_a_body_too_large_is_not_read(self):
        # only the header says so: the answer comes before any of it
        import http.client
        c = http.client.HTTPConnection(self.url.removeprefix("http://"), timeout=5)
        c.putrequest("POST", "/api/push")
        c.putheader("X-Barch-Token", "secret")
        c.putheader("Content-Length", str(MAX_BODY + 1))
        c.endheaders()
        self.assertEqual(c.getresponse().status, 413)
        c.close()

    def test_bad_queries(self):
        self.assertEqual(self.call("/api/series?source=pc&metric=a&range=forever")[0], 400)
        self.assertEqual(self.call("/api/series?source=pc&metric=a&points=x")[0], 400)
        self.assertEqual(self.call("/api/nothing")[0], 404)
        self.assertEqual(self.call("/api/series?source=pc&metric=none")[1]["points"], [])

    def test_status_and_snapshots(self):
        _, d = self.call("/api/status")
        self.assertEqual((d["ok"], d["fw"]["a"]["error"]), (True, "timed out"))
        self.assertEqual(self.call("/api/snapshot/nas")[1]["snapshot"], {"host": "x"})
        self.assertEqual(list(self.call("/api/snapshot/fw")[1]["sites"]), ["a"])

    def test_sample_now(self):
        self.assertEqual(self.call("/api/sample", {})[0], 200)
        self.assertEqual(self.asked, [1])


class Token(unittest.TestCase):
    def test_empty_never_matches(self):
        self.assertFalse(token_ok("", ""))
        self.assertFalse(token_ok("", None))
        self.assertFalse(token_ok("a", None))
        self.assertTrue(token_ok("a", "a"))

    def test_no_token_no_service(self):
        with self.assertRaises(SystemExit):
            require_token({}, "collector")


if __name__ == "__main__":
    unittest.main()
