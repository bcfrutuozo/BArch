#!/usr/bin/env python3
"""agent/psu.py: the power supply (MSI MPG Ai1300TS / Ai1600TS) over its USB cable, read only.

    barch psu status [--json]   one reading: output and input power, efficiency, temperature, fan, the
                                rails, and the current of every +12 V wire of the two 12V-2x6 connectors
    barch psu watch [seconds]   the same every second (a load test), one line per reading, with the peaks

barch-events samples it every interval into metrics (psu.*) and events (psu.pin, psu.alert, psu.down,
psu.up). `decode()`, `summarize()`, `metrics()` and `changes()` are pure and covered by
agent/tests/test_psu.py.

Protocol: 64-byte HID reports, `51 <register>` reads and `FA 51` is the handshake MSI Center sends on
connect (after a cold boot the PSU answers nothing before it). The layout comes from ImtyOSS/psutop
(MeltAlarm) and boboom66/msi-psu-monitor, both MIT. Writes exist in that protocol (`50 ...`: fan, OCP
limits, the protection itself) and none is here: request() refuses anything outside REQUESTS. The udev
rule (system/files/etc/udev/rules.d/70-barch-psu.rules) opens the device to the user of the session.
"""
from __future__ import annotations

import fcntl
import glob
import json
import os
import select
import stat
import sys
import time
from pathlib import Path

VENDOR = 0x0DB0
MODELS = {0xAA6F: "MPG Ai1300TS", 0x808C: "MPG Ai1600TS"}
REPORT = 64
REPLY_S = 0.5
LOCK = "/run/lock/msi-psu.lock"      # the one psutop takes, so the two do not interleave requests
LOCK_S = 1.0

HANDSHAKE = (0xFA, 0x51)
TELEMETRY = (0x51, 0xE0)
SAFEGUARD = (0x51, 0xC1)             # 12V-2x6 protection: status of each connector
FLAGS = (0x51, 0xE1)                 # protection flags
CONFIG = (0x51, 0xC0)                # the PSU's own per-wire limits
REQUESTS = {HANDSHAKE: 3, TELEMETRY: 46, SAFEGUARD: 44, FLAGS: 20, CONFIG: 10}   # → shortest valid reply

# The wire limits are psutop's (MeltAlarm): physics of the 12V-2x6 contact, the same for any GPU.
PIN_RATING_A = 9.5                   # contact rating
PIN_ALARM_A = 10.5
UNEVEN_A = 3.0                       # hottest minus coolest wire of a connector...
UNEVEN_MIN_AVG_A = 3.0               # ...while the average wire carries at least this (idle is noise)
UNEVEN_CLEAR_A = 2.5
CONFIRM = 2                          # samples in a row before a wire is reported (one is a load step)
HOT_C = 70
DOWN_MISSES = 3
SAFEGUARD_TEXT = {1: "a wire over its limit", 2: "uneven wires", 3: "a wire over 18 A"}
FLAG_NAMES = ["OCP 12 V", "OCP 5 V", "OCP 3.3 V"] + [f"OCP connector {c} wire {w}" for c in (1, 2) for w in range(1, 7)] \
    + ["over power", "over temperature", "fan failure"]


class PsuError(Exception):
    pass


# ---------------------------------------------------------------- device

def find() -> tuple[str, int] | None:
    """(/dev/hidrawN, product id) of a supported PSU, from sysfs (no device is opened)."""
    for d in sorted(glob.glob("/sys/class/hidraw/hidraw*")):
        try:
            uevent = (Path(d) / "device/uevent").read_text()
        except OSError:
            continue
        for line in uevent.splitlines():
            if line.startswith("HID_ID="):
                try:
                    _, vid, pid = (int(x, 16) for x in line[7:].split(":"))
                except ValueError:
                    continue
                if vid == VENDOR and pid in MODELS:
                    return "/dev/" + Path(d).name, pid
    return None


def accept(req: tuple[int, int], raw: bytes) -> bytes | None:
    """The reply to `req` (from the register's data on), None when the report answers something else
    (another program's request reaches every reader). Raises on a refusal or a short reply."""
    if raw[:2] != bytes(req):
        return None
    if len(raw) < REQUESTS[req]:
        raise PsuError(f"short reply to {req[0]:02X} {req[1]:02X} ({len(raw)} bytes)")
    if raw[2] == 0xFE and (req == HANDSHAKE or not any(raw[3:])):
        raise PsuError(f"the PSU refused {req[0]:02X} {req[1]:02X}")
    return raw[2:]


def request(fd: int, req: tuple[int, int]) -> bytes:
    if req not in REQUESTS:
        raise PsuError("not an allowed request")
    while select.select([fd], [], [], 0)[0]:         # what other readers left in the queue
        os.read(fd, REPORT)
    os.write(fd, bytes((0, *req)) + bytes(REPORT - len(req)))     # report id 0 (none), then 64 bytes
    end = time.monotonic() + REPLY_S
    while (left := end - time.monotonic()) > 0:
        if not select.select([fd], [], [], left)[0]:
            break
        data = accept(req, os.read(fd, REPORT))
        if data is not None:
            return data
    raise PsuError(f"no reply to {req[0]:02X} {req[1]:02X}")


class Lock:
    """flock shared with psutop, best effort: a stuck holder never stops the reading."""

    def __enter__(self):
        self.fd = None
        try:
            fd = os.open(LOCK, os.O_WRONLY | os.O_CREAT | os.O_NOFOLLOW | os.O_NONBLOCK | os.O_CLOEXEC, 0o666)
        except OSError:
            return self
        if not stat.S_ISREG(os.fstat(fd).st_mode):
            os.close(fd)
            return self
        self.fd = fd
        end = time.monotonic() + LOCK_S
        while True:
            try:
                fcntl.flock(fd, fcntl.LOCK_EX | fcntl.LOCK_NB)
                return self
            except OSError:
                if time.monotonic() >= end:
                    return self
                time.sleep(0.01)

    def __exit__(self, *_):
        if self.fd is not None:
            os.close(self.fd)


def read(config: bool = False) -> dict:
    """The raw replies of one reading as hex, ready for summarize()."""
    dev = find()
    if not dev:
        raise PsuError("no supported PSU on USB (its cable goes to JUSB1)")
    try:
        fd = os.open(dev[0], os.O_RDWR | os.O_NONBLOCK | os.O_CLOEXEC)
    except PermissionError:
        raise PsuError(f"no permission to open {dev[0]}: install system/files/etc/udev/rules.d/70-barch-psu.rules") from None
    except OSError as e:
        raise PsuError(f"{dev[0]}: {e.strerror}") from None
    try:
        with Lock():
            request(fd, HANDSHAKE)
            raw = {"model": MODELS[dev[1]], "telemetry": request(fd, TELEMETRY).hex()}
            for key, req in (("safeguard", SAFEGUARD), ("flags", FLAGS)) + ((("config", CONFIG),) if config else ()):
                try:
                    raw[key] = request(fd, req).hex()
                except PsuError:
                    raw[key] = ""           # the telemetry is worth having without it
        return raw
    except OSError as e:
        raise PsuError(f"{dev[0]}: {e.strerror}") from None
    finally:
        os.close(fd)


# ---------------------------------------------------------------- decoding (pure)

def lin11(data: bytes, at: int) -> float:
    """PMBus LINEAR11, little endian, as MSI uses it: signed 5-bit exponent, unsigned mantissa."""
    w = data[at] | data[at + 1] << 8
    exp = w >> 11
    return (w & 0x7FF) * 2.0 ** (exp - 32 if exp > 15 else exp)


def decode(data: bytes) -> dict:
    """The E0 block (44 bytes of data)."""
    if len(data) < 44:
        raise PsuError(f"short telemetry ({len(data)} bytes)")
    v = [lin11(data, i) for i in range(0, 44, 2)]
    d = {"amps": {"12v": v[0], "5v": v[1], "3v3": v[2]}, "pins": [v[3:9], v[9:15]],
         "out_w": v[15], "eff": v[16], "temp": v[17], "fan": v[18],
         "volts": {"12v": v[19], "5v": v[20], "3v3": v[21]}}
    if not (10 <= d["volts"]["12v"] <= 14):       # a PSU that powers this machine is near 12 V
        raise PsuError(f"implausible telemetry (12 V rail at {d['volts']['12v']:.2f} V)")
    return d


def summarize(raw: dict, now: float | None = None) -> dict:
    """The raw replies as the snapshot everything else reads. Pure: no I/O."""
    d = decode(bytes.fromhex(raw["telemetry"]))
    s: dict = {"at": int(time.time() if now is None else now), "model": raw.get("model", ""), "out_w": round(d["out_w"], 1),
               "eff": round(d["eff"], 2), "temp": round(d["temp"], 1), "fan": int(d["fan"]),
               "volts": {k: round(x, 3) for k, x in d["volts"].items()}, "amps": {k: round(x, 2) for k, x in d["amps"].items()},
               "connectors": [], "flags": [], "problems": []}
    s["in_w"] = round(s["out_w"] * 100 / s["eff"], 1) if 30 < s["eff"] <= 100 else None
    sg = bytes.fromhex(raw.get("safeguard") or "")
    codes = [sg[0], sg[21]] if len(sg) >= 22 else [None, None]
    for i, pins in enumerate(d["pins"]):
        avg = sum(pins) / len(pins)
        c = {"n": i + 1, "pins": [round(p, 3) for p in pins], "avg": round(avg, 2), "max": round(max(pins), 2),
             "spread": round(max(pins) - min(pins), 2), "hot": pins.index(max(pins)) + 1,
             "watts": round(sum(pins) * d["volts"]["12v"], 1), "in_use": any(pins), "safeguard": codes[i]}
        s["connectors"].append(c)
        if max(pins) >= PIN_RATING_A:
            s["problems"].append(f"connector {c['n']}: wire {c['hot']} carries {c['max']:.1f} A (rated {PIN_RATING_A} A)")
        if avg >= UNEVEN_MIN_AVG_A and c["spread"] >= UNEVEN_A:
            s["problems"].append(f"connector {c['n']}: {c['spread']:.1f} A between the hottest wire ({c['hot']}) and the coolest")
        if codes[i]:
            s["problems"].append(f"connector {c['n']}: the PSU's Safeguard+ reports " + SAFEGUARD_TEXT.get(codes[i], f"status {codes[i]}"))
    fl = bytes.fromhex(raw.get("flags") or "")
    s["flags"] = [name for name, b in zip(FLAG_NAMES, fl) if b]
    s["problems"] += [f"protection: {name}" for name in s["flags"]]
    if s["temp"] >= HOT_C:
        s["problems"].append(f"the PSU is at {s['temp']:.0f} °C")
    cfg = bytes.fromhex(raw.get("config") or "")
    if len(cfg) >= 8:
        s["config"] = {"enabled": cfg[0] == 1, "wire_a": lin11(cfg, 1), "uneven_a": lin11(cfg, 3),
                       "wire_s": cfg[5], "uneven_s": cfg[6], "cutoff_s": cfg[7]}
        if not s["config"]["enabled"]:
            s["problems"].append("the PSU's Safeguard+ protection is off")
    return s


def metrics(s: dict) -> list[tuple[str, float]]:
    """psu.out_w / in_w / eff / temp / fan / <12v|5v|3v3>.v|a, and for each connector carrying current
    psu.c<n>.max / spread / avg / watts / p<1-6>."""
    rows = [("psu.out_w", s["out_w"]), ("psu.eff", s["eff"]), ("psu.temp", s["temp"]), ("psu.fan", float(s["fan"]))]
    if s.get("in_w") is not None:
        rows.append(("psu.in_w", s["in_w"]))
    for rail in ("12v", "5v", "3v3"):
        rows += [(f"psu.{rail}.v", s["volts"][rail]), (f"psu.{rail}.a", s["amps"][rail])]
    for c in s["connectors"]:
        if not c["in_use"]:
            continue
        p = f"psu.c{c['n']}."
        rows += [(p + k, c[k]) for k in ("max", "spread", "avg", "watts")]
        rows += [(f"{p}p{i + 1}", a) for i, a in enumerate(c["pins"])]
    return rows


def changes(s: dict, st: dict) -> list[tuple[str, dict]]:
    """What the snapshot holds that `st` (kept by the caller between samples) has not reported yet:

      psu.pin    connector, wire, amps, spread, reason over|alarm|uneven, text   the same thing in CONFIRM samples in a row
      psu.alert  what, text                                                a Safeguard+ status or a protection flag appeared
    """
    out: list[tuple[str, dict]] = []
    cons = st.setdefault("connectors", {})
    for c in s["connectors"]:
        p = cons.setdefault(str(c["n"]), {"count": {}, "said": {}, "safeguard": 0})
        conds = {"alarm": c["max"] >= PIN_ALARM_A, "over": c["max"] >= PIN_RATING_A,
                 "uneven": c["avg"] >= UNEVEN_MIN_AVG_A and c["spread"] >= UNEVEN_A}
        clears = {"alarm": c["max"] < PIN_RATING_A, "over": c["max"] < PIN_RATING_A - 0.5,
                  "uneven": c["avg"] >= UNEVEN_MIN_AVG_A and c["spread"] < UNEVEN_CLEAR_A}
        texts = {"alarm": f"o fio {c['hot']} está com {c['max']:.1f} A (o contato aguenta {PIN_RATING_A} A)",
                 "over": f"o fio {c['hot']} está com {c['max']:.1f} A (o contato aguenta {PIN_RATING_A} A)",
                 "uneven": f"corrente desigual: {c['spread']:.1f} A entre o fio {c['hot']} ({c['max']:.1f} A) e o mais frio"}
        for reason, on in conds.items():
            p["count"][reason] = p["count"].get(reason, 0) + 1 if on else 0
            if clears[reason]:
                p["said"].pop(reason, None)
            if p["count"][reason] >= CONFIRM and not p["said"].get(reason):
                p["said"][reason] = True
                if reason == "alarm":
                    p["said"]["over"] = True           # the louder one says it
                out.append(("psu.pin", {"connector": c["n"], "wire": c["hot"], "amps": c["max"], "spread": c["spread"],
                                        "reason": reason, "text": f"Conector 12V-2x6 {c['n']}: {texts[reason]}"}))
        code = c["safeguard"]
        if code is not None:
            if code and code != p["safeguard"]:
                out.append(("psu.alert", {"what": f"safeguard {code}",
                                          "text": f"A fonte acusou problema no conector 12V-2x6 {c['n']}: {SAFEGUARD_TEXT.get(code, f'status {code}')}"}))
            p["safeguard"] = code
    new = [f for f in s["flags"] if f not in st.get("flags", [])]
    if new:
        out.append(("psu.alert", {"what": ", ".join(new), "text": "Proteção da fonte ativada: " + ", ".join(new)}))
    st["flags"] = s["flags"]
    return out


def text(s: dict) -> str:
    lines = [f"{s['model']}: {s['out_w']:.0f} W out" + (f", {s['in_w']:.0f} W from the wall" if s.get("in_w") else "")
             + f", {s['eff']:.1f}% efficient, {s['temp']:.0f} °C, fan " + (f"{s['fan']} rpm" if s["fan"] else "stopped"),
             "rails: " + " · ".join(f"{n} {s['volts'][k]:.2f} V {s['amps'][k]:.1f} A" for k, n in (("12v", "12V"), ("5v", "5V"), ("3v3", "3.3V")))]
    for c in s["connectors"]:
        if not c["in_use"]:
            lines.append(f"12V-2x6 #{c['n']}: no current")
            continue
        lines.append(f"12V-2x6 #{c['n']}: {c['watts']:.0f} W · wires " + " ".join(f"{p:.2f}" for p in c["pins"])
                     + f" A · spread {c['spread']:.2f} A (hottest: {c['hot']})")
    if "config" in s:
        g = s["config"]
        lines.append(f"Safeguard+: {'on' if g['enabled'] else 'OFF'}, wire {g['wire_a']:.1f} A for {g['wire_s']} s, "
                     f"uneven {g['uneven_a']:.1f} A for {g['uneven_s']} s, cuts after {g['cutoff_s']} s")
    lines.append("problems: " + ("none" if not s["problems"] else "; ".join(s["problems"])))
    return "\n".join(lines)


def watch(every: float) -> int:
    peak = {"out_w": 0.0, "max": 0.0, "spread": 0.0, "temp": 0.0}
    try:
        while True:
            try:
                s = summarize(read())
            except PsuError as e:
                print(f"{time.strftime('%H:%M:%S')} {e}", flush=True)
            else:
                cs = [c for c in s["connectors"] if c["in_use"]]
                peak["out_w"], peak["temp"] = max(peak["out_w"], s["out_w"]), max(peak["temp"], s["temp"])
                for c in cs:
                    peak["max"], peak["spread"] = max(peak["max"], c["max"]), max(peak["spread"], c["spread"])
                print(f"{time.strftime('%H:%M:%S')} {s['out_w']:4.0f} W {s['eff']:5.1f}% {s['temp']:3.0f} °C  "
                      + "  ".join(f"#{c['n']} " + " ".join(f"{p:5.2f}" for p in c["pins"]) + f"  Δ{c['spread']:.2f}" for c in cs)
                      + ("  !! " + "; ".join(s["problems"]) if s["problems"] else ""), flush=True)
            time.sleep(every)
    except KeyboardInterrupt:
        print(f"\npeaks: {peak['out_w']:.0f} W, wire {peak['max']:.2f} A, spread {peak['spread']:.2f} A, {peak['temp']:.0f} °C")
        return 0


def main(argv: list[str]) -> int:
    args = [a for a in argv if not a.startswith("--")]
    sub, as_json = (args[0] if args else "status"), "--json" in argv
    if sub == "watch":
        try:
            every = max(0.2, float(args[1])) if len(args) > 1 else 1.0
        except ValueError:
            print(__doc__, file=sys.stderr)
            return 2
        return watch(every)
    if sub != "status":
        print(__doc__, file=sys.stderr)
        return 2
    try:
        s = summarize(read(config=True))
    except PsuError as e:
        print(json.dumps({"ok": False, "error": str(e)}) if as_json else f"psu: {e}", file=sys.stdout if as_json else sys.stderr)
        return 1
    print(json.dumps({"ok": True, **s}, ensure_ascii=False) if as_json else text(s))
    return 0 if not s["problems"] else 1


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
