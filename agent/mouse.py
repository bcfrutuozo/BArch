#!/usr/bin/env python3
"""agent/mouse.py: the Corsair Scimitar Elite Wireless SE's battery over USB (Linux), read only.

    barch mouse status [--json]   how it is plugged in (receiver, cable, asleep, none) and its battery
                                  (while barch-lightsd runs, and on Windows: what it last wrote,
                                  the device is its own)

Each reading is also written to ~/.local/state/barch/mouse.json, the file barch-lightsd writes
(control/src/machine/mousestate.h, the same keys): BArch Control's Keys page reads it on both systems.
The bar's mouse widget (quickshell/mouse) runs `barch mouse status --json` every two minutes and warns at
20 % and 10 %.

Protocol: Corsair's "Bragi" (control/src/machine/corsair.cpp, which also lights the mouse and plays
its buttons): 64-byte reports on the vendor collection FF42:0001 of the Slipstream receiver
(1b1c:2b00) or of the mouse on its cable (1b1c:2b22). `<address> 02 <property> 00` reads a property; the
reply is `<address & 7> 02 <error> <value...>`. Only reads are here (request() refuses anything else): which
of the receiver's places the mouse holds (0x36) and the battery in tenths of a percent (0x0F).
The udev rule (system/files/etc/udev/rules.d/70-barch-control.rules) opens the device to the user of the
session. `usage()`, `hid_id()`, `paired()`, `battery()` and `state()` are pure and covered by
agent/tests/test_mouse.py.
"""
from __future__ import annotations

import glob
import json
import os
import select
import sys
import time
from pathlib import Path

VENDOR = 0x1B1C
WIRED, RECEIVER = 0x2B22, 0x2B00          # the cable first: plugged in to charge, the mouse talks through it
USAGE = 0xFF420001                        # the collection that takes commands
REPORT = 64
REPLY_S = 0.5
RECEIVER_ADDRESS = 0x08
GET = 0x02
PAIRED, BATTERY = 0x36, 0x0F
STALE_S = 15 * 60                         # older: barch-lightsd is not running (mousestate.h's kStale)
LOCK = Path(os.environ.get("XDG_RUNTIME_DIR", "/tmp")) / "barch-lightsd.lock"          # lightsettings.h: held while it runs
STATE = Path(os.environ.get("XDG_STATE_HOME", Path.home() / ".local/state")) / "barch/mouse.json"


class MouseError(Exception):
    pass


# ---------------------------------------------------------------- pure

def usage(descriptor: bytes) -> int:
    """A vendor collection's usage page << 16 | usage, from the first bytes of its report descriptor
    (06 <low> <high> 09 <usage>); 0 for anything else."""
    if len(descriptor) < 5 or descriptor[0] != 0x06 or descriptor[3] != 0x09:
        return 0
    return (descriptor[1] | descriptor[2] << 8) << 16 | descriptor[4]


def hid_id(uevent: str) -> tuple[int, int] | None:
    """(vendor, product) from a hidraw's device/uevent (HID_ID=0003:00001B1C:00002B00)."""
    for line in uevent.splitlines():
        if line.startswith("HID_ID="):
            try:
                _, vid, pid = (int(x, 16) for x in line[7:].split(":"))
            except ValueError:
                return None
            return vid, pid
    return None


def paired(reply: bytes) -> int:
    """The mouse's address from the receiver's 0x36 reply (a bit per place, while it is awake); 0: asleep or off."""
    places = reply[3] if len(reply) > 3 else 0
    for n in range(1, 8):
        if places >> n & 1:
            return RECEIVER_ADDRESS | n
    return 0


def battery(reply: bytes) -> int:
    """Percent from the 0x0F reply (tenths of a percent, little endian); -1 when short."""
    return (reply[3] | reply[4] << 8) // 10 if len(reply) > 4 else -1


def state(link: str, level: int = -1, now: float | None = None) -> dict:
    """What mouse.json holds: link receiver|cable|asleep|none, battery percent or -1, at (epoch seconds)."""
    return {"link": link, "battery": level, "at": int(time.time() if now is None else now)}


# ---------------------------------------------------------------- device

def find() -> tuple[str, int] | None:
    """(/dev/hidrawN, product) of the collection that takes commands, the cable first; no device is opened."""
    found = {}
    for d in sorted(glob.glob("/sys/class/hidraw/hidraw*")):
        try:
            ids = hid_id((Path(d) / "device/uevent").read_text())
            if not ids or ids[0] != VENDOR or ids[1] not in (WIRED, RECEIVER):
                continue
            with open(Path(d) / "device/report_descriptor", "rb") as f:
                if usage(f.read(5)) == USAGE:
                    found.setdefault(ids[1], "/dev/" + Path(d).name)
        except OSError:
            continue
    for product in (WIRED, RECEIVER):
        if product in found:
            return found[product], product
    return None


def request(fd: int, address: int, prop: int) -> bytes:
    """Reads one property; the reply from its third byte on (the error byte, then the value)."""
    if prop not in (PAIRED, BATTERY) or not 0x08 <= address <= 0x0F:
        raise MouseError("not an allowed request")
    while select.select([fd], [], [], 0)[0]:          # what came before (another reader's replies reach every reader)
        os.read(fd, REPORT)
    os.write(fd, bytes((0, address, GET, prop, 0)) + bytes(REPORT - 4))       # report id 0 (none), then 64 bytes
    end = time.monotonic() + REPLY_S
    while (left := end - time.monotonic()) > 0:
        if not select.select([fd], [], [], left)[0]:
            break
        r = os.read(fd, REPORT)
        if len(r) < 3 or r[0] != address & 0x07 or r[1] != GET:
            continue
        if r[2] != 0:
            raise MouseError(f"the mouse refused property {prop:#04x} (error {r[2]})")
        return r
    raise MouseError("the mouse did not answer")


def read() -> dict:
    dev = find()
    if not dev:
        return state("none")
    path, product = dev
    try:
        fd = os.open(path, os.O_RDWR | os.O_CLOEXEC)
    except PermissionError:
        raise MouseError(f"no permission on {path}: the udev rule 70-barch-control.rules is not installed") from None
    except OSError as e:
        raise MouseError(f"{path}: {e.strerror}") from None
    try:
        if product == WIRED:
            return state("cable", battery(request(fd, RECEIVER_ADDRESS, BATTERY)))
        address = paired(request(fd, RECEIVER_ADDRESS, PAIRED))
        if not address:
            return state("asleep")
        return state("receiver", battery(request(fd, address, BATTERY)))
    finally:
        os.close(fd)


def lightsd() -> bool:
    """Whether barch-lightsd holds the mouse (Linux): two programs asking it would read each other's replies."""
    import fcntl          # not on Windows
    try:
        with open(LOCK, "rb") as f:
            fcntl.flock(f, fcntl.LOCK_SH | fcntl.LOCK_NB)
    except BlockingIOError:
        return True
    except OSError:
        return False
    return False


def save(s: dict):
    STATE.parent.mkdir(parents=True, exist_ok=True)
    tmp = STATE.with_suffix(".tmp")
    tmp.write_text(json.dumps(s) + "\n")
    tmp.replace(STATE)


def text(s: dict) -> str:
    if s["link"] == "none":
        return "Scimitar: not plugged in (neither the receiver nor the cable)"
    if s["link"] == "asleep":
        return "Scimitar: the receiver is there, the mouse is off or asleep"
    if s["link"] == "cable":          # it always says 100 % there (OpenLinkHub saw the same)
        return "Scimitar: on its cable, charging"
    if s["battery"] < 0:              # the cable just came out
        return "Scimitar: through the receiver, its level not read yet"
    return f"Scimitar: {s['battery']}%, through the receiver"


def main(argv: list[str]) -> int:
    args = [a for a in argv if not a.startswith("--")]
    as_json = "--json" in argv
    if (args[0] if args else "status") != "status":
        print(__doc__, file=sys.stderr)
        return 2
    if sys.platform != "linux" or lightsd():          # it holds the mouse and writes the file; only read it
        try:
            s = json.loads(STATE.read_text())
        except (OSError, ValueError):
            s = None
        if not s or time.time() - s.get("at", 0) >= STALE_S:
            e = "not read lately by barch-lightsd, which holds the mouse"
            print(json.dumps({"ok": False, "error": e}) if as_json else f"mouse: {e}", file=sys.stdout if as_json else sys.stderr)
            return 1
        print(json.dumps({"ok": True, **s}) if as_json else text(s))
        return 0
    try:
        s = read()
    except MouseError as e:
        print(json.dumps({"ok": False, "error": str(e)}) if as_json else f"mouse: {e}", file=sys.stdout if as_json else sys.stderr)
        return 1
    try:
        save(s)
    except OSError as e:
        print(f"mouse: could not write {STATE}: {e}", file=sys.stderr)
    print(json.dumps({"ok": True, **s}) if as_json else text(s))
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
