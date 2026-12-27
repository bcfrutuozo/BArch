#!/usr/bin/env python3
"""How bright the room is, by the webcam: what the "Room Light" appearance asks (theme/Theme.qml).

    ambient.py look [--now]     one reading and what it means for the theme (JSON); --now: this reading alone decides
    ambient.py read             one reading and nothing else: for calibrating (JSON)
    ambient.py status           the last answer and the last readings, the camera left alone (JSON)

The camera's own exposure would hide the darkness (a dark room comes out as bright as any), so it is held still for the
second and a half a reading takes and given back afterwards: the picture's brightness is then proportional to the light.
The frames only exist in this process's memory, nothing of them is written or sent; what is kept is one number per reading.

The room decides, the hour says how much light "bright" takes. Each hour has two lines, so a cloud, or the screen's own
glow, does not flip the theme back and forth, and two readings in a row must agree. `changed` is true only when the room
did change: a mode picked by hand in the meantime stays until then. A camera another program is using is never touched
(`hold`: the mode stays as it is); one that is absent or covered (black, and not after a dark room) leaves the choice to the hours (`schedule`).
`classify()`, `decide()` and `level()` are pure (agent/tests/test_ambient.py). Linux only.
"""
from __future__ import annotations

import glob
import json
import os
import re
import signal
import subprocess
import sys
import time
from pathlib import Path

HOME = Path.home()
STATE = Path(os.environ.get("XDG_STATE_HOME", HOME / ".local/state")) / "barch" / "ambient.json"

# light, in brightness per 100 ms of exposure: below the first line it is dark, above the second it is bright
DAY = (60.0, 90.0)
NIGHT = (80.0, 120.0)
AGREE = 2                   # readings in a row before the room is said to have changed
STALE_S = 15 * 60           # after a pause this long (sleep, lock, camera in use) one reading is enough
BLIND_S = 8 * 3600          # how long a black picture is still taken for the dark room seen before it
KEEP = 300                  # readings remembered: a day of them

WIDTH, HEIGHT = 160, 120
EXPOSURE = 333              # 33.3 ms: four whole cycles of a lamp's flicker on 60 Hz mains
LONGEST = 2047              # to tell a covered lens from a very dark room
FRAMES = 8
BLACK = 16.0                # what black is in the camera's YUV
COVERED = 0.5               # above black, on average, at the longest exposure


def level(luma: float, exposure: int) -> float:
    return round(max(0.0, luma - BLACK) * 1000 / exposure, 1)


def is_day(hour: int, start: int, end: int) -> bool:
    return start <= hour < end


def classify(value: float, day: bool, room: str | None) -> str:
    """"light" or "dark"; between the two lines, what it already was (or the nearer line, when nothing is known)."""
    low, high = DAY if day else NIGHT
    if value < low:
        return "dark"
    if value > high:
        return "light"
    return room or ("light" if value >= (low + high) / 2 else "dark")


def decide(state: dict, value: float, day: bool, now: float, at_once: bool = False) -> tuple[dict, bool]:
    """The state after this reading, and whether the room changed with it."""
    room = state.get("room")
    says = classify(value, day, room)
    if says == room:
        return {**state, "room": room, "count": 0, "at": now, "level": value}, False
    count = int(state.get("count") or 0) + 1
    if room and not at_once and count < AGREE and now - float(state.get("at") or 0) < STALE_S:
        return {**state, "count": count, "at": now, "level": value}, False
    return {**state, "room": says, "count": 0, "at": now, "level": value}, True


def still_dark(state: dict, now: float) -> bool:
    """A black picture right after a dark room is that room with the dark theme on (its screens were most of the light),
    not a covered lens: going by the hour there would light the screens, see them, and go back, over and over."""
    return state.get("room") == "dark" and now - float(state.get("at") or 0) < BLIND_S


# ---------------------------------------------------------------- the camera

class Absent(Exception):
    pass


class Busy(Exception):
    pass


def camera() -> str:
    for p in sorted(glob.glob("/dev/v4l/by-id/*-video-index0")):
        return os.path.realpath(p)
    raise Absent("no webcam")


def in_use(dev: str) -> bool:
    for fd in glob.glob("/proc/[0-9]*/fd/*"):
        try:
            if os.readlink(fd) == dev:
                return True
        except OSError:
            pass
    return False


def v4l2(dev: str, *args: str) -> bytes:
    try:
        r = subprocess.run(["v4l2-ctl", "-d", dev, *args], capture_output=True, timeout=15)
    except subprocess.TimeoutExpired as e:
        raise Busy("the webcam did not answer") from e
    except OSError as e:
        raise Absent("v4l2-ctl is missing") from e
    if r.returncode:
        text = r.stderr.decode(errors="replace").strip()
        raise (Busy if "busy" in text.lower() else Absent)(text.splitlines()[-1] if text else "the webcam refused")
    return r.stdout


def luma(dev: str, exposure: int) -> float:
    v4l2(dev, "-c", f"exposure_time_absolute={exposure}")
    raw = v4l2(dev, f"--set-fmt-video=width={WIDTH},height={HEIGHT},pixelformat=YUYV",
               "--stream-mmap", f"--stream-count={FRAMES}", "--stream-to=-")
    size = WIDTH * HEIGHT * 2
    if len(raw) < size:
        raise Busy("no picture came")
    return sum(raw[-size::2]) / (size // 2)         # the last frame; every other byte is brightness


def controls(dev: str) -> dict[str, int]:
    text = v4l2(dev, "-C", "auto_exposure,exposure_time_absolute,gain").decode()
    return {k: int(v) for k, v in re.findall(r"(\w+): (-?\d+)", text)}


def measure() -> float | None:
    """The light in the room; None when the lens is covered."""
    dev = camera()
    if in_use(dev):
        raise Busy("the webcam is in use")
    was = controls(dev)
    if not {"auto_exposure", "exposure_time_absolute", "gain"} <= was.keys():
        raise Absent("this webcam's exposure cannot be held")
    # manual at our own exposure: a reading that was killed before it gave the camera back
    ours = was["auto_exposure"] == 1 and was["exposure_time_absolute"] in (EXPOSURE, LONGEST)
    try:
        v4l2(dev, "-c", "auto_exposure=1")
        v4l2(dev, "-c", "gain=0")
        y = luma(dev, EXPOSURE)
        if y - BLACK < COVERED and luma(dev, LONGEST) - BLACK < COVERED:
            return None
        return level(y, EXPOSURE)
    finally:
        v4l2(dev, "-c", f"gain={was['gain']}")
        if was["auto_exposure"] == 1 and not ours:
            v4l2(dev, "-c", f"exposure_time_absolute={was['exposure_time_absolute']}")
        else:
            v4l2(dev, "-c", f"auto_exposure={3 if ours else was['auto_exposure']}")


def locked() -> bool:
    try:
        r = subprocess.run(["qs", "-p", str(HOME / ".config/quickshell/lock"), "ipc", "call", "lock", "state"],
                           capture_output=True, text=True, timeout=5)
        return bool(json.loads(r.stdout or "{}").get("locked"))
    except (OSError, ValueError, subprocess.TimeoutExpired):
        return False


# ---------------------------------------------------------------- the command

def load() -> dict:
    try:
        d = json.loads(STATE.read_text())
        return d if isinstance(d, dict) else {}
    except (OSError, ValueError):
        return {}


def save(state: dict):
    STATE.parent.mkdir(parents=True, exist_ok=True)
    tmp = STATE.with_suffix(".tmp")
    tmp.write_text(json.dumps(state))
    tmp.replace(STATE)


def hours() -> tuple[int, int]:
    """The schedule's, from theme-auto, the one place they are written."""
    try:
        text = (Path(__file__).resolve().parents[1] / "bin/.local/bin/theme-auto").read_text()
    except OSError:
        text = ""
    got = dict(re.findall(r"^(DAY|NIGHT)_START=(\d+)", text, re.M))
    return int(got.get("DAY", 8)), int(got.get("NIGHT", 18))


def look(at_once: bool) -> dict:
    state = load()
    day = is_day(time.localtime().tm_hour, *hours())
    if not at_once and locked():
        return {"ok": True, "source": "hold", "reason": "locked", "changed": False}
    try:
        value = measure()
    except Busy as e:
        return {"ok": True, "source": "hold", "reason": str(e), "changed": False}
    except Absent as e:
        value, why = None, str(e)
    else:
        why = "the webcam is covered"
        if value is None and still_dark(state, time.time()):
            return {"ok": True, "source": "room", "mode": "dark", "level": 0.0, "changed": False, "pending": 0}
    if value is None:
        save({**state, "room": None, "count": 0})       # the next reading starts over
        return {"ok": True, "source": "schedule", "reason": why, "mode": "light" if day else "dark", "changed": False}
    now = time.time()
    state, changed = decide(state, value, day, now, at_once)
    state["log"] = [*(state.get("log") or []), [int(now), value, state["room"]]][-KEEP:]
    save(state)
    return {"ok": True, "source": "room", "mode": state["room"], "level": value, "changed": changed,
            "lines": DAY if day else NIGHT, "pending": state["count"]}


def main(argv: list[str]) -> int:
    signal.signal(signal.SIGTERM, lambda *_: sys.exit(143))     # the camera is given back on the way out
    what = argv[0] if argv else ""
    if what == "look":
        out = look("--now" in argv)
    elif what == "read":
        try:
            value = measure()
            out = {"ok": True, "level": value, "covered": value is None}
        except (Busy, Absent) as e:
            out = {"ok": False, "error": str(e)}
    elif what == "status":
        out = {"ok": True, "day": DAY, "night": NIGHT, **load()}
    else:
        print(__doc__, file=sys.stderr)
        return 2
    print(json.dumps(out))
    return 0 if out["ok"] else 1


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
