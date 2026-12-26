#!/usr/bin/env python3
"""agent/ups.py: the UPS (a Ragtech One Up Nitro 1400 on USB) through NUT's own driver, read only.

    barch ups status [--json]    charge, mains, load, battery voltage, temperature, the last power cuts
    barch ups battery YYYY-MM    when its battery was put in (the panel shows its age)
    ups.py serve                 what barch-ups.service runs: the driver, and what it says into STATE

`serve` starts NUT's `ragtech` driver (no upsd: one computer, one reader) and listens on its socket, where it
writes nothing but DUMPALL. Every change of state goes to ~/.local/state/barch/ups.json at once, the numbers every
WRITE_S; the bar's icon and barch-events (ups.* metrics and events) read that file. The driver is given no
`allow_shutdown`, without which it refuses to switch the UPS off: on this one, the firmware would not come back by itself.
`parse()`, `summarize()`, `track()`, `metrics()` and `changes()` are pure and covered by agent/tests/test_ups.py.

On Windows, where that driver does not build, agent/ups_win.py asks the UPS instead and barch-reportd is who runs `serve`: it
gets a line of JSON for each event (what the rules of barch-events say on Linux) and for the metrics, and ends it by closing its input.

The driver came after NUT 2.8.5, the one in Arch: scripts/build-ups-driver.sh builds it until a package has it.
"""
from __future__ import annotations

import glob
import json
import os
import re
import shlex
import signal
import socket
import subprocess
import sys
import threading
import time
from pathlib import Path

HOME = Path.home()
STATE = HOME / ".local/state/barch/ups.json"              # what is true now
CUTS = HOME / ".local/state/barch/ups-cuts.json"          # the power cuts, newest last
CONF = HOME / ".config/barch/ups.json"                    # {"battery_since": "2024-01"}
DRIVERS = (Path("/usr/lib/nut/ragtech"), HOME / ".local/share/barch/nut/ragtech")
PORT = "/dev/serial/by-id/usb-Ragtech_*-if00"

WRITE_S = 10
STALE_S = 45                  # a file older than this: nobody is reading the UPS
KEEP_CUTS = 50
LOW_PCT = 20
FULL_PCT = 95                 # under it on mains, the battery is being charged (the driver has no flag for it)
CONFIRM = 3                   # readings in a row before a warning about the battery is believed
OLD_MONTHS = 36               # a lead battery lasts some 2 to 4 years
POLL_S = 2                    # Windows: as NUT's drivers
WINDOWS = sys.platform == "win32"
SERVICE = "barch-reportd: BArch Control, History, This PC" if WINDOWS else "systemctl --user status barch-ups"
# Windows' notifications: title, and whether it goes through Do Not Disturb (on Linux: agent/rules.json)
SAY = {"ups.battery": ("Power cut", True), "ups.mains": ("Power is back", False), "ups.low": ("UPS battery low", True),
       "ups.replace": ("The UPS needs a new battery", True), "ups.alarm": ("UPS problem", True),
       "ups.down": ("UPS not answering", False), "ups.up": ("UPS is back", False)}


# ---------------------------------------------------------------- pure

def parse(line: str, v: dict) -> bool | None:
    """One line of the driver's socket into `v`; True/False when it says the data is good/stale."""
    try:
        w = shlex.split(line)
    except ValueError:
        return None
    if len(w) >= 3 and w[0] == "SETINFO":
        v[w[1]] = w[2]
    elif len(w) >= 2 and w[0] == "DELINFO":
        v.pop(w[1], None)
    elif w == ["DATAOK"]:
        return True
    elif w == ["DATASTALE"]:
        return False
    return None


def num(v: dict, key: str) -> float | None:
    try:
        return float(v[key])
    except (KeyError, ValueError):
        return None


def summarize(v: dict, st: dict, now: float) -> dict:
    """The driver's variables as a snapshot. `st` counts the readings in a row that ask for a new battery. The
    driver's own CHRG/DISCHRG are not used: NUT makes them up from a charge that wobbles between 99.6 and 100 %."""
    flags = v.get("ups.status", "").split()
    charge, volts, amps = num(v, "battery.charge"), num(v, "output.voltage"), num(v, "output.current")
    on_battery = "OB" in flags
    alarm = v.get("ups.alarm", "")
    asks = "RB" in flags or "battery" in alarm.lower()
    st["replace"] = st.get("replace", 0) + 1 if asks else 0
    return {
        "ok": True, "at": round(now, 1),
        "model": f"{v.get('ups.mfr', '')} {v.get('ups.model', '')}".strip(),
        "on_battery": on_battery,
        "charge": charge,
        "charging": not on_battery and charge is not None and charge < FULL_PCT,
        "low": "LB" in flags or (on_battery and charge is not None and charge <= LOW_PCT),
        "replace": st["replace"] >= CONFIRM,
        "overload": "OVER" in flags,
        "alarm": alarm,
        "mains_v": num(v, "input.voltage"), "out_v": volts, "battery_v": num(v, "battery.voltage"),
        "load_pct": num(v, "ups.load"),
        "load_va": round(volts * amps) if volts is not None and amps is not None else None,
        "max_va": num(v, "ups.power.nominal"), "max_w": num(v, "ups.realpower.nominal"),
        "temp": num(v, "ups.temperature"),
    }


def track(s: dict, cuts: list[dict]) -> bool:
    """Keep the power cuts: a new one when the UPS goes to battery, its end when the mains are back. True when
    something was written that must be saved now."""
    last = cuts[-1] if cuts else None
    running = last is not None and last.get("end") is None
    if s["on_battery"]:
        if not running:
            cuts.append({"start": s["at"], "end": None, "from_pct": s["charge"], "to_pct": s["charge"],
                         "from_v": s["battery_v"], "min_v": s["battery_v"], "max_load_pct": s["load_pct"]})
            del cuts[:-KEEP_CUTS]
            return True
        for key, src, pick in (("to_pct", "charge", min), ("min_v", "battery_v", min), ("max_load_pct", "load_pct", max)):
            if s[src] is not None:
                last[key] = s[src] if last[key] is None else pick(last[key], s[src])
        return False
    if running:
        last["end"] = s["at"]
        return True
    return False


def urgent(old: dict | None, new: dict) -> bool:
    """Whether the bar must know now, not at the next round."""
    keys = ("ok", "on_battery", "charging", "low", "replace", "overload", "alarm", "known")
    return old is None or any(old.get(k) != new.get(k) for k in keys)


def months(since: str, today: time.struct_time) -> int | None:
    m = re.fullmatch(r"(\d{4})-(0[1-9]|1[0-2])", since or "")
    return (today.tm_year - int(m[1])) * 12 + today.tm_mon - int(m[2]) if m else None


def metrics(s: dict) -> list[tuple[str, float]]:
    """ups.charge / mains.v / battery.v / load.pct / load.va / temp / on_battery."""
    names = (("ups.charge", "charge"), ("ups.mains.v", "mains_v"), ("ups.battery.v", "battery_v"),
             ("ups.load.pct", "load_pct"), ("ups.load.va", "load_va"), ("ups.temp", "temp"))
    return [(m, float(s[k])) for m, k in names if s.get(k) is not None] + [("ups.on_battery", float(s["on_battery"]))]


def lasted(seconds: float) -> str:
    n = max(0, round(seconds))
    return f"{n} s" if n < 60 else f"{n // 60} min" if n < 3600 else f"{n // 3600} h {n % 3600 // 60:02d} min"


def changes(s: dict, st: dict, now: float) -> list[tuple[str, dict]]:
    """What `st` (kept by the caller) has not heard yet, each with a text:

      ups.battery   the mains went out        ups.mains    they are back (seconds)
      ups.low       the charge is ending      ups.replace  the UPS asks for a new battery
      ups.alarm     overload, or a fault      ups.down / ups.up   it stopped answering, it answers again
    """
    out: list[tuple[str, dict]] = []

    def edge(key: str, on: bool) -> bool:
        was, st[key] = st.get(key, False), on
        return on and not was

    if not s.get("ok"):
        # not one that was never here, nor a service that is only starting
        if s.get("known") and edge("down", True):
            out.append(("ups.down", {"text": f"The UPS stopped answering: {s.get('error', '')}"}))
        return out
    if st.get("down"):
        st["down"] = False
        out.append(("ups.up", {"text": "The UPS answers again"}))
    charge = "?" if s["charge"] is None else f"{s['charge']:.0f}"
    if edge("on_battery", s["on_battery"]):
        st["since"] = s["at"]
        load = "" if s["load_pct"] is None else f", {s['load_pct']:.0f}% load"
        out.append(("ups.battery", {"charge": s["charge"], "text": f"The mains went out: on battery, {charge}%{load}"}))
    elif not s["on_battery"] and st.get("since"):
        t = now - st.pop("since")
        out.append(("ups.mains", {"seconds": round(t), "charge": s["charge"],
                                  "text": f"The mains are back after {lasted(t)}: battery at {charge}%"}))
    if edge("low", s["low"] and s["on_battery"]):
        out.append(("ups.low", {"charge": s["charge"], "text": f"The UPS is running out: {charge}%. Save your work and shut down"}))
    if edge("replace", s["replace"]):
        out.append(("ups.replace", {"text": "The UPS says its battery is old, missing or faulty: time for a new one"}))
    what = ", ".join(x for x in ("overload" if s["overload"] else "", s["alarm"]) if x)
    if what and what != st.get("alarm"):
        out.append(("ups.alarm", {"what": what, "text": f"The UPS reports a problem: {what}"}))
    st["alarm"] = what
    return out


def text(s: dict) -> str:
    if not s.get("ok"):
        return f"ups: {s.get('error', 'no reading')}"
    f = lambda x, unit, d=0: "?" if x is None else f"{x:.{d}f}{unit}"  # noqa: E731
    mode = "ON BATTERY" if s["on_battery"] else "on mains, charging" if s["charging"] else "on mains"
    lines = [f"{s['model']}: {mode}, battery {f(s['charge'], '%')} ({f(s['battery_v'], ' V', 1)}), {f(s['temp'], ' °C')}",
             f"mains {f(s['mains_v'], ' V')}, load {f(s['load_pct'], '%')} ({f(s['load_va'], ' VA')} of {f(s['max_va'], '')})"]
    if s.get("battery_months") is not None:
        n = s["battery_months"]
        lines.append(f"battery {n // 12} years {n % 12} months old" + (" (they last some 2 to 4 years)" if s["battery_old"] else ""))
    if s["replace"]:
        lines.append("THE UPS ASKS FOR A NEW BATTERY")
    if s["low"]:
        lines.append("BATTERY LOW")
    if s["overload"] or s["alarm"]:
        lines.append("problem: " + ", ".join(x for x in ("overload" if s["overload"] else "", s["alarm"]) if x))
    for c in reversed(s.get("cuts", [])[-5:]):
        lines.append(f"cut {time.strftime('%Y-%m-%d %H:%M', time.localtime(c['start']))}: "
                     + ("still going" if c.get("end") is None else lasted(c["end"] - c["start"]))
                     + f", {f(c['from_pct'], '%')} to {f(c['to_pct'], '%')}, down to {f(c['min_v'], ' V', 1)}")
    return "\n".join(lines)


# ---------------------------------------------------------------- files

def load(path: Path, default):
    try:
        d = json.loads(path.read_text(encoding="utf-8"))
        return d if isinstance(d, type(default)) else default
    except (OSError, ValueError):
        return default


def save(path: Path, data) -> None:
    path.parent.mkdir(parents=True, exist_ok=True)
    tmp = path.with_name(path.name + ".tmp")
    tmp.write_text(json.dumps(data, ensure_ascii=False), encoding="utf-8")
    for last in (False, False, False, True):
        try:
            tmp.replace(path)
            return
        except PermissionError:          # Windows: someone is reading it this instant
            if last:
                raise
            time.sleep(0.05)


def current(now: float | None = None) -> dict:
    """The last reading, not ok when nobody has written it for STALE_S."""
    now = time.time() if now is None else now
    s = load(STATE, {})
    if not s:
        return {"ok": False, "known": False, "error": f"never read ({SERVICE})"}
    if s.get("ok") and now - s.get("at", 0) > STALE_S:
        return {**s, "ok": False, "known": True, "error": f"no reading for a while ({SERVICE})"}
    return s


# ---------------------------------------------------------------- serve

class Reader:
    def __init__(self):
        self.last: dict | None = load(STATE, {}) or None
        self.known = bool(self.last and self.last.get("known"))
        self.cuts: list[dict] = load(CUTS, [])
        if self.cuts and self.cuts[-1].get("end") is None and self.last:      # it ended while this was not running
            self.cuts[-1]["end"] = max(self.cuts[-1]["start"], self.last.get("at", 0))
            save(CUTS, self.cuts)
        self.st: dict = {}
        self.wrote = 0.0
        self.stopping = False
        self.child: subprocess.Popen | None = None
        self.told: dict = {}          # Windows: what changes() has said
        self.missing = self.reported = 0.0

    def put(self, s: dict) -> None:
        now = time.time()
        if not urgent(self.last, s) and now - self.wrote < WRITE_S:
            return
        save(STATE, s)
        self.last, self.wrote = s, now

    def tell(self, s: dict) -> None:
        """Windows: events and metrics to barch-reportd. Not answering counts after a minute, as in barch-events."""
        now = time.time()
        self.missing = 0.0 if s["ok"] else self.missing or now
        if s["ok"] or now - self.missing > 60:
            for name, data in changes(s, self.told, now):
                title, urgent_ = SAY[name]
                print(json.dumps({"event": name, "title": title, "text": data["text"] + ".", "urgent": urgent_}), flush=True)
        if s["ok"] and now - self.reported >= WRITE_S:
            self.reported = now
            print(json.dumps({"metrics": dict(metrics(s))}), flush=True)

    def down(self, error: str) -> None:
        # nothing of an old reading stays: a charge nobody confirms is worse than none
        s = {"ok": False, "known": self.known, "at": round(time.time(), 1), "error": error,
             "model": (self.last or {}).get("model", ""), "cuts": self.cuts[-10:]}
        self.put(s)
        if WINDOWS:
            self.tell(s)

    def reading(self, v: dict) -> None:
        s = summarize(v, self.st, time.time())
        if s["charge"] is None:
            return
        self.known = True
        if track(s, self.cuts):
            save(CUTS, self.cuts)
        n = months(load(CONF, {}).get("battery_since", ""), time.localtime())
        self.put({**s, "known": True, "cuts": self.cuts[-10:], "battery_months": n, "battery_old": n is not None and n >= OLD_MONTHS})
        if WINDOWS:
            self.tell(s)

    def session_win(self) -> str:
        """The UPS asked every POLL_S; returns why it ended."""
        sys.path.insert(0, str(Path(__file__).resolve().parent))
        import ups_win
        name = ups_win.port()
        if name is None:
            return "it is not on USB"
        try:
            port = ups_win.Port(name)
        except OSError as e:
            return f"its port {name} does not open ({e.strerror})"
        try:
            calib, misses = None, 0
            while not self.stopping:
                calib = calib or port.ask(ups_win.CALIB)
                r = port.ask(ups_win.MAIN) if calib else None
                v = ups_win.variables(r, calib[0]) if r else None
                misses = 0 if v else misses + 1
                if v:
                    self.reading(v)
                elif misses >= 5:          # one answer cut short is common
                    return "it does not answer"
                time.sleep(POLL_S)
        except OSError as e:          # unplugged, or the PC slept
            return f"its port went away ({e.strerror})"
        finally:
            port.close()
        return "stopped"

    def session(self, driver: Path, port: str) -> str:
        """One life of the driver; returns why it ended."""
        run = Path(os.environ.get("RUNTIME_DIRECTORY") or f"{os.environ['XDG_RUNTIME_DIR']}/barch-ups")
        run.mkdir(mode=0o700, parents=True, exist_ok=True)
        env = {**os.environ, "NUT_STATEPATH": str(run), "NUT_ALTPIDPATH": str(run), "NUT_PIDPATH": str(run)}
        sock = run / "ragtech-ups"
        sock.unlink(missing_ok=True)
        self.child = subprocess.Popen([str(driver), "-s", "ups", "-x", f"port={port}", "-F"], env=env,
                                      stdin=subprocess.DEVNULL, start_new_session=True)
        try:
            until = time.time() + 40
            while not sock.exists():
                if self.child.poll() is not None or self.stopping:
                    return "its driver could not read it"
                if time.time() > until:
                    return "its driver does not start"
                time.sleep(0.3)
            with socket.socket(socket.AF_UNIX) as c:
                c.settimeout(5)
                c.connect(str(sock))
                c.sendall(b"DUMPALL\n")
                return self.listen(c)
        except OSError as e:
            return f"its driver went away ({e})"
        finally:
            self.child.terminate()
            try:
                self.child.wait(5)
            except subprocess.TimeoutExpired:
                self.child.kill()
                self.child.wait()

    def listen(self, c: socket.socket) -> str:
        v: dict[str, str] = {}
        buf, good, heard = b"", False, time.time()
        while not self.stopping:
            try:
                data = c.recv(65536)
                if not data:
                    return "its driver stopped"
                buf += data
                heard = time.time()
            except TimeoutError:
                if time.time() - heard > 30:
                    return "its driver went silent"
                continue
            *lines, buf = buf.split(b"\n")
            for line in lines:
                said = parse(line.decode(errors="replace"), v)
                if said is not None:
                    good = said
            # one round of the driver ends in "quiet": only then do the values belong together
            if not good:
                self.down("it does not answer its driver")
            elif v.get("driver.state") == "quiet":
                self.reading(v)
        return "stopped"

    def stop(self, *_) -> None:
        self.stopping = True

    def serve(self) -> int:
        signal.signal(signal.SIGTERM, self.stop)
        signal.signal(signal.SIGINT, self.stop)
        if WINDOWS:          # whoever started this is gone when the input ends
            threading.Thread(target=lambda: (sys.stdin.read(), self.stop()), daemon=True).start()
        while not self.stopping:
            if WINDOWS:
                why = self.session_win()
                if not self.stopping:
                    self.down(why)
                    time.sleep(5)
                continue
            driver = next((d for d in DRIVERS if os.access(d, os.X_OK)), None)
            port = next(iter(glob.glob(PORT)), None)
            if driver is None:
                why = "NUT's ragtech driver is missing (scripts/build-ups-driver.sh)"
            elif port is None:
                why = "it is not on USB"
            elif not os.access(port, os.R_OK | os.W_OK):
                why = "no permission on its port (70-barch-ups.rules)"
            else:
                why = self.session(driver, os.path.realpath(port))
            if self.stopping:
                break
            print(f"ups: {why}", flush=True) if (self.last or {}).get("error") != why else None
            self.down(why)
            for _ in range(20):
                if not self.stopping:
                    time.sleep(0.5)
        return 0


def main(argv: list[str]) -> int:
    args = [a for a in argv if not a.startswith("--")]
    sub, as_json = (args[0] if args else "status"), "--json" in argv
    if sub == "serve":
        return Reader().serve()
    if sub == "battery" and len(args) == 2:
        if months(args[1], time.localtime()) is None:
            print("ups: the month as YYYY-MM", file=sys.stderr)
            return 2
        save(CONF, {**load(CONF, {}), "battery_since": args[1]})
        print(json.dumps({"ok": True, "battery_since": args[1]}) if as_json else f"battery since {args[1]}")
        return 0
    if sub != "status":
        print(__doc__, file=sys.stderr)
        return 2
    s = current()
    print(json.dumps(s, ensure_ascii=False) if as_json else text(s))
    return 0 if s.get("ok") and not (s["replace"] or s["low"] or s["overload"] or s["alarm"]) else 1


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
