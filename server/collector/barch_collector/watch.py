"""What the collector samples by itself: the NAS and the firewalls, with agent/nas.py and agent/pfsense.py
(install.sh copies them next to this package; in the repo they are read where they are). Read only.

The rules are the ones of agent/events.py: an outage is said after three misses in a row, once, and a
key that was refused is left alone for an hour. That hour is kept in the database: a container that
restarts in a loop must not become the burst of refused keys the firewall's login protection bans.
"""
from __future__ import annotations

import os
import sys
import threading
import time
from pathlib import Path

for _p in (os.environ.get("BARCH_AGENT", ""), str(Path(__file__).resolve().parents[1] / "agent"),
           str(Path(__file__).resolve().parents[3] / "agent") if len(Path(__file__).resolve().parents) > 3 else ""):
    if _p and (Path(_p) / "nas.py").exists():
        sys.path.insert(0, _p)
        break
import nas  # noqa: E402
import pfsense  # noqa: E402

RETRY_S = 30
MISSES = 3


def log(*a) -> None:
    print("[collector]", *a, flush=True)


class Nas:
    """One sample of the NAS at a time; `snap` is the last answer."""

    source = "nas"

    def __init__(self, cfg: dict, store, collect=None, certs=None):
        self.cfg, self.store = cfg, store
        self.collect = collect or (lambda conf: nas.collect(conf, certs=False))
        self.certs = certs or nas.check_certs
        self.snap: dict = {}
        self.at = 0
        self.error = ""
        self.fails = 0
        self.next = 0.0
        self.last_certs = 0.0

    def due(self, now: float) -> bool:
        return now >= self.next

    def sample(self, now: float) -> None:
        every = max(60, int(self.cfg["nas_every_s"]))
        conf = nas.load_conf()
        if not conf:
            self.error = "not configured"
            self.next = now + every
            return
        self.next = now - now % every + every          # on the clock, set first: a failure below waits its turn
        st = self.store.state("nas")
        auth_until = float(st.get("auth_until") or 0)
        if now < auth_until:
            self.error = "the API key was refused"
            self.next = auth_until
            return
        snap = self.collect(conf)
        events: list[tuple[str, dict]] = []
        if not snap["reachable"]:
            self.error = str(snap["error"])[:200]
            self.fails += 1
            if "refused" in self.error and "key" in self.error:
                st["auth_until"] = now + float(self.cfg["auth_backoff_s"])
                self.next = st["auth_until"]
                self.store.record(self.source, int(now), [], [("nas.auth", {"error": self.error})], {"nas": st})
                return
            if self.fails < MISSES:
                self.next = min(self.next, now + RETRY_S)
            elif st.get("up") is not False:
                st["up"] = False
                events.append(("nas.down", {"error": self.error}))
            self.store.record(self.source, int(now), [("nas.up", 0.0)], events, {"nas": st})
            return
        self.fails, self.error = 0, ""
        st.pop("auth_until", None)
        if st.get("up") is False:
            events.append(("nas.up", {}))
        st["up"] = True
        if now - self.last_certs >= float(self.cfg["certs_every_s"]):
            self.last_certs = now
            snap["certs"] = self.certs(conf)
        elif "certs" in self.snap:
            snap["certs"] = self.snap["certs"]
        events += nas.changes(snap, st, now, float(self.cfg["nas_grace_s"]), float(self.cfg["cert_warn_days"]))
        self.store.record(self.source, int(now), [("nas.up", 1.0)] + nas.metrics(snap), events, {"nas": st})
        self.snap, self.at = snap, int(now)


class Firewall:
    """One site's pfSense. The log lines are counted and dropped: they are not kept here."""

    source = "fw"

    def __init__(self, site: str, cfg: dict, store, collect=None):
        self.site, self.cfg, self.store = site, cfg, store
        self.collect = collect or pfsense.collect_site
        self.snap: dict = {}
        self.at = 0
        self.error = ""
        self.fails = 0
        self.next = 0.0

    def due(self, now: float) -> bool:
        return now >= self.next

    def sample(self, now: float) -> None:
        every = max(60, int(self.cfg["fw_every_s"]))
        self.next = now - now % every + every
        conf = pfsense.load_conf()
        if not conf or self.site not in conf["sites"]:
            self.error = "not configured"
            return
        name = "fw:" + self.site
        st = self.store.state(name)
        auth_until = float(st.get("auth_until") or 0)
        if now < auth_until:
            self.error = "the API key was refused"
            self.next = auth_until
            return
        key = pfsense._key(self.site)
        snap = self.collect(self.site, conf, conf.get("dnsbl_probe") or pfsense.DEFAULT_PROBE, conf.get("dnsbl_vip") or pfsense.DEFAULT_VIP)
        events: list[tuple[str, dict]] = []
        if not snap["reachable"]:
            self.error = str(snap["error"])[:200]
            if not snap["auth"]:
                st["auth_until"] = now + float(self.cfg["auth_backoff_s"])
                self.next = st["auth_until"]
                if st.get("auth") is not False:
                    st["auth"] = False
                    events.append(("fw.auth", {"site": self.site, "error": self.error}))
                self.store.record(self.source, int(now), [], events, {name: st})
                return
            self.fails += 1
            if self.fails < MISSES:
                self.next = min(self.next, now + RETRY_S)
            elif st.get("up") is not False:
                st["up"] = False
                events.append(("fw.down", {"site": self.site, "error": self.error}))
            self.store.record(self.source, int(now), [(f"fw.{key}.up", 0.0)], events, {name: st})
            return
        self.fails, self.error = 0, ""
        st["auth"] = True
        st.pop("auth_until", None)
        if st.get("up") is False:
            events.append(("fw.up", {"site": self.site}))
        st["up"] = True
        changed, blocked = pfsense.changes(snap, st, now, conf.get("ignore_macs") or [])
        self.store.record(self.source, int(now), [(f"fw.{key}.up", 1.0)] + pfsense.metrics(snap) + blocked, events + changed, {name: st})
        self.snap, self.at = {k: v for k, v in snap.items() if k != "log"}, int(now)


class Sampler:
    def __init__(self, cfg: dict, store, clock=time.time):
        self.cfg, self.store, self.clock = cfg, store, clock
        self.nas = Nas(cfg, store)
        self.firewalls: dict[str, Firewall] = {}
        self.wake = threading.Event()
        self.pruned = ""

    def sources(self) -> list:
        conf = (pfsense.load_conf() or {}).get("sites") or {}
        for site in conf:
            self.firewalls.setdefault(site, Firewall(site, self.cfg, self.store))
        for site in [s for s in self.firewalls if s not in conf]:
            del self.firewalls[site]
        return [self.nas, *self.firewalls.values()]

    def now(self) -> None:
        """Sample at once (POST /api/sample); a refused key still waits its hour."""
        for s in [self.nas, *list(self.firewalls.values())]:
            s.next = 0.0
        self.wake.set()

    def step(self, now: float) -> float:
        """Whatever is due; returns when the next one is."""
        sources = self.sources()
        for s in sources:
            if not s.due(now):
                continue
            before = s.error
            try:
                s.sample(now)
            except Exception as e:  # noqa: BLE001  one source's failure never costs the others
                s.error = f"{type(e).__name__}: {e}"[:200]
            if s.error != before:
                log(getattr(s, "site", s.source) + ":", s.error or "answering again")
        day = time.strftime("%Y-%m-%d", time.localtime(now))
        if day != self.pruned:
            self.pruned = day
            n = self.store.prune(now, int(self.cfg["raw_days"]), int(self.cfg["hourly_days"]), int(self.cfg["events_days"]))
            if n:
                log(n, "samples folded into hours")
        return min(s.next for s in sources)

    def loop(self) -> None:
        while True:
            wait = 60.0
            try:
                wait = self.step(self.clock()) - self.clock()
            except Exception as e:  # noqa: BLE001
                log("loop:", e)
            self.wake.wait(max(5.0, min(300.0, wait)))
            self.wake.clear()
