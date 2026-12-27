#!/usr/bin/env python3
"""agent/sensors.py: what barch-sensors read (control/src/sensors), for barch-events and `barch sensors`.

    barch sensors [--json]   who listens to the one reader of the machine, how often, and what it cost

barch-sensors.service is the only one that reads the processor, the graphics card, the fans and the power supply; this
asks it over its socket. `rows()` is pure and covered by agent/tests/test_sensors.py.
"""
from __future__ import annotations

import json
import os
import socket
import sys
import time

SLOWEST_MS = 60000


def path() -> str:
    return os.environ.get("BARCH_SENSORS") or os.path.join(os.environ.get("XDG_RUNTIME_DIR") or f"/run/user/{os.getuid()}", "barch-sensors.sock")


def rows(names: list, values: list) -> list[tuple[str, float]]:
    """The readings that have a name in metrics.db, in its units: _gb is GiB, _mb millions of bytes a second. The power
    supply's and the UPS's are left out: their own modules turn them into metrics."""
    out = []
    for (device, name, kind, high, metric), v in zip(names, values):
        if name == "Swap used" and high:
            out.append(("swap.pct", 100.0 * v / high))
        if not metric or metric.startswith(("psu.", "ups.")):
            continue
        out.append((metric, v / 2**30 if metric.endswith("_gb") else v / 1e6 if metric.endswith("_mb") else float(v)))
        if metric == "ram.used_gb" and high:
            out.append(("ram.pct", 100.0 * v / high))
        elif metric == "gpu.vram_gb" and high:
            out.append(("gpu.vram_pct", 100.0 * v / high))
        elif metric == "cpu.temp":
            out.append(("temp.k10temp", float(v)))
    return out


class Client:
    """One line to the service, kept open: each ask() brings the average since the one before."""

    def __init__(self, name: str = "barch-events"):
        self.name = name
        self.sock: socket.socket | None = None
        self.buffer = b""
        self.names: list = []

    def close(self):
        if self.sock:
            self.sock.close()
        self.sock, self.buffer, self.names = None, b"", []

    def _lines(self, until: float):
        while True:
            line, found, rest = self.buffer.partition(b"\n")
            if found:
                self.buffer = rest
                yield json.loads(line)
                continue
            left = until - time.monotonic()
            if left <= 0:
                raise TimeoutError
            self.sock.settimeout(left)
            got = self.sock.recv(65536)
            if not got:
                raise ConnectionError
            self.buffer += got

    def ask(self, timeout: float = 6.0) -> dict | None:
        """{"rows": [(metric, value)], "psu": {model, telemetry...} or {"error"}}, or None: the service is not there."""
        try:
            if not self.sock:
                self.sock = socket.socket(socket.AF_UNIX, socket.SOCK_STREAM)
                self.sock.settimeout(2)
                self.sock.connect(path())
            asked, now = time.time(), None
            self.sock.settimeout(2)
            self.sock.sendall(json.dumps({"as": self.name, "want": "all", "every": SLOWEST_MS}).encode() + b"\n")
            for o in self._lines(time.monotonic() + timeout):
                if o.get("k") == "names":
                    self.names = o["names"]
                elif o.get("at", 0) < asked - 0.5:          # told by itself, before this question
                    continue
                elif o.get("k") == "now":
                    now = o
                elif o.get("k") == "psu" and now:
                    if len(now["v"]) != len(self.names):
                        raise ValueError("another list")
                    return {"rows": rows(self.names, now["v"]), "psu": o}
        except (OSError, ValueError, TimeoutError, ConnectionError):
            self.close()
        return None


def who() -> dict | None:
    try:
        with socket.socket(socket.AF_UNIX, socket.SOCK_STREAM) as s:
            s.settimeout(3)
            s.connect(path())
            s.sendall(b'{"want":"who"}\n')
            return json.loads(s.makefile().readline())
    except (OSError, ValueError):
        return None


def main(argv: list[str]) -> int:
    o = who()
    if not o:
        print(json.dumps({"ok": False, "error": "barch-sensors.service is not running"}) if "--json" in argv else "barch-sensors.service is not running")
        return 1
    o.pop("k", None)
    if "--json" in argv:
        print(json.dumps({"ok": True, **o}))
        return 0
    share = 100 * o["cpu_s"] / max(1.0, o["up_s"])
    print(f"One reader for all: {share:.2f} % of one thread of the processor since it started, {o['up_s'] / 3600:.1f} h ago "
          f"({o['small']} small looks, {o['whole']} whole ones)")
    for c in o["clients"]:
        print(f"  {c['as']:<34} {c['want']:<6} every {c['every'] / 1000:g} s")
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
