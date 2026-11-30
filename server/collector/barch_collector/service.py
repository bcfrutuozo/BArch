"""The history of the house in one place, as a service in its own container on the NAS (s6: custom-services.d).

    python3 -m barch_collector serve [--config /config/config.json]

It samples the NAS (Unraid's API) and the firewalls (pfSense's) every five minutes, whichever system
the PC runs or with it off, and takes what the PCs send about themselves (the power supply, the
temperatures), averaged by the minute. Read only towards everything it samples.

HTTP (port 8341), every call with the header X-Barch-Token; `range` is like 24h, 7d, 12w, 1y:
    GET  /api/status                              sources, errors, how much is kept
    GET  /api/metrics[?source=nas]                every series and its last value
    GET  /api/series?source=&metric=&range=7d     one series: average, minimum and maximum per bucket [&points=240]
    GET  /api/events?range=30d[&source=&q=&limit=]
    GET  /api/hosts?range=30d[&host=]             which system each PC was running, and when
    GET  /api/snapshot/nas | /api/snapshot/fw     the last whole answer; nothing is asked again for it
    POST /api/push        {"host": "pc", "system": "windows", "samples": [{"ts": 1, "metrics": {"psu.out_w": {"avg": 1, "min": 1, "max": 1, "n": 60}}}]}
                          (a metric may be a bare number); the same sample twice is the same sample
    POST /api/sample      sample now
    POST /api/restart     end the process: s6 starts it again (after install.sh)
"""
from __future__ import annotations

import json
import os
import socketserver
import sys
import threading
import time
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
from pathlib import Path
from urllib.parse import parse_qs, urlparse

from .auth import require_token, token_ok
from .store import Store, check_push, parse_range

DEFAULTS = {"db": "/config/data/collector.db", "port": 8341, "nas_every_s": 300, "fw_every_s": 300, "certs_every_s": 21600,
            "nas_grace_s": 900, "cert_warn_days": 10, "auth_backoff_s": 3600, "raw_days": 7, "hourly_days": 400, "events_days": 180}
MAX_BODY = 2 * 1024 * 1024


def load_config(path: str) -> dict:
    cfg = dict(DEFAULTS)
    p = Path(path)
    for f in (p, p.with_name("secrets.json")):          # settings, then the token (never in the repository)
        if f.exists():
            cfg.update(json.loads(f.read_text()))
    return cfg


def make_handler(s, token: str):
    store, cfg = s.store, s.cfg

    class H(BaseHTTPRequestHandler):
        timeout = 30          # a client that says nothing does not hold a thread

        def log_message(self, *a):
            pass

        def _send(self, code: int, obj) -> None:
            body = json.dumps(obj, ensure_ascii=False).encode()
            self.send_response(code)
            self.send_header("Content-Type", "application/json")
            self.send_header("Content-Length", str(len(body)))
            self.end_headers()
            self.wfile.write(body)

        def _auth(self) -> bool:
            if token_ok(token, self.headers.get("X-Barch-Token")):
                return True
            self._send(401, {"ok": False, "error": "token"})
            return False

        def _source(self, x) -> dict:
            return {"at": x.at, "error": x.error, "next": int(x.next)}

        def do_GET(self):
            if not self._auth():
                return
            u = urlparse(self.path)
            q = parse_qs(u.query)
            parts = [x for x in u.path.split("/") if x]
            arg = lambda k, d="": (q.get(k) or [d])[0]  # noqa: E731
            now = time.time()
            firewalls = dict(s.firewalls)
            try:
                if parts == ["api", "status"]:
                    return self._send(200, {"ok": True, **store.status(), "nas": self._source(s.nas),
                                            "fw": {k: self._source(f) for k, f in firewalls.items()},
                                            "db_bytes": os.path.getsize(cfg["db"]) if os.path.exists(cfg["db"]) else 0})
                if parts == ["api", "metrics"]:
                    return self._send(200, {"ok": True, "metrics": store.metrics(arg("source"))})
                if parts == ["api", "series"]:
                    return self._send(200, {"ok": True, **store.series(arg("source"), arg("metric"), now,
                                                                       parse_range(arg("range", "24h")), int(arg("points", "240")))})
                if parts == ["api", "events"]:
                    return self._send(200, {"ok": True, "events": store.events(now, parse_range(arg("range", "30d")), arg("source"),
                                                                               arg("q"), int(arg("limit", "200")))})
                if parts == ["api", "hosts"]:
                    return self._send(200, {"ok": True, "spans": store.spans(now, parse_range(arg("range", "30d")), arg("host"))})
                if parts == ["api", "snapshot", "nas"]:
                    return self._send(200, {"ok": True, **self._source(s.nas), "snapshot": s.nas.snap})
                if parts == ["api", "snapshot", "fw"]:
                    return self._send(200, {"ok": True, "sites": {k: {**self._source(f), "snapshot": f.snap} for k, f in firewalls.items()}})
            except ValueError as e:
                return self._send(400, {"ok": False, "error": str(e)})
            return self._send(404, {"ok": False, "error": "not found"})

        def _body(self) -> bytes | None:
            try:
                n = int(self.headers.get("Content-Length") or 0)
            except ValueError:
                n = -1
            if not 0 <= n <= MAX_BODY:
                self.close_connection = True
                self._send(413 if n > MAX_BODY else 400, {"ok": False, "error": "body"})
                return None
            return self.rfile.read(n)

        def do_POST(self):
            if not self._auth():
                return
            body = self._body()
            if body is None:
                return
            parts = [x for x in urlparse(self.path).path.split("/") if x]
            if parts == ["api", "push"]:
                now = time.time()
                try:
                    # what is about to be folded is not taken: it would not be in its hour
                    host, system, rows, skipped = check_push(json.loads(body), now, now - int(cfg["raw_days"]) * 86400 + 3600)
                    new = store.push(host, system, rows)
                except (ValueError, RecursionError) as e:
                    return self._send(400, {"ok": False, "error": str(e)})
                return self._send(200, {"ok": True, "new": new, "skipped": skipped})
            if parts == ["api", "sample"]:
                s.now()
                return self._send(200, {"ok": True})
            if parts == ["api", "restart"]:
                self._send(200, {"ok": True})
                threading.Timer(0.5, lambda: os._exit(0)).start()
                return
            return self._send(404, {"ok": False, "error": "not found"})

    return H


class Server(ThreadingHTTPServer):
    daemon_threads = True

    def server_bind(self):
        socketserver.TCPServer.server_bind(self)          # HTTPServer also asks the DNS for its own name: half a minute when it is down
        self.server_name, self.server_port = self.server_address[:2]


def serve(cfg_path: str) -> None:
    # where nas.py and pfsense.py look for the URLs and keys
    os.environ.setdefault("BARCH_NAS_CONF", str(Path(cfg_path).with_name("nas.json")))
    os.environ.setdefault("BARCH_FW_CONF", str(Path(cfg_path).with_name("pfsense.json")))
    from .watch import Sampler, log          # after the environment: those modules read it when imported
    cfg = load_config(cfg_path)
    token = require_token(cfg, "collector")
    Path(cfg["db"]).parent.mkdir(parents=True, exist_ok=True)
    s = Sampler(cfg, Store(cfg["db"]))
    names = [getattr(x, "site", x.source) for x in s.sources()]
    threading.Thread(target=s.loop, daemon=True).start()
    srv = Server(("0.0.0.0", int(cfg["port"])), make_handler(s, token))
    log(f"sampling {', '.join(names)}, listening on {cfg['port']}")
    srv.serve_forever()


def main(argv: list[str]) -> int:
    if argv[:1] == ["serve"]:
        serve(argv[argv.index("--config") + 1] if "--config" in argv else "/config/config.json")
        return 0
    print(__doc__)
    return 2


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
