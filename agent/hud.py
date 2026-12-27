#!/usr/bin/env python3
"""MangoHud's settings (the Game HUD switch, the palette) without ending the game that is open.

    hud.py <state dir>          the wanted MangoHud.conf comes on stdin (theme/Theme.qml sends it)

MangoHud reads its file again whenever it is written, in a thread of its own and without a lock: written while a game is
open, 0.8.4 may end the game (its issue #2253). So with a game open the file is never touched: the panel is shown or
hidden through MangoHud's own socket (`control=mangohud-%p`), and what is wanted is written when the last game closes.
Until then this waits on the kernel (the games' pidfds, inotify), without ever waking by itself to look.
"""
import fcntl
import json
import os
import re
import select
import socket
import struct
import sys
import time
from pathlib import Path

import ctypes

SOCKET = "mangohud-"
IN_OPEN, IN_CLOSE_WRITE = 0x20, 0x8
TRIES = (1, 3, 8, 20, 45)          # seconds after a game opens the file: it answers only once it draws


def shown(conf):
    return "no_display" not in (line.strip() for line in conf.splitlines())


def watches(fdinfo, inode):
    """whether an inotify of this /proc/<pid>/fdinfo/<fd> looks at the file with that number"""
    return any(int(m, 16) == inode for m in re.findall(r"^inotify wd:\S+ ino:([0-9a-f]+)", fdinfo, re.M))


def socket_names(unix):
    """of /proc/net/unix: the abstract sockets of MangoHud that listen"""
    return sorted(set(re.findall(r"@(" + SOCKET + r"\d+)", unix)))


def due(panels, want, start):
    """the games whose panel is not as wanted: panels is {game: shown now}, start how the ones never touched began"""
    return [g for g, now in panels.items() if (start if now is None else now) != want]


# ---- the machine
def started(pid):
    try:
        return Path(f"/proc/{pid}/stat").read_text().rsplit(")", 1)[1].split()[19]
    except (OSError, IndexError):
        return None


def games(conf):
    """the processes with a MangoHud that watches the file"""
    try:
        inode = os.stat(conf).st_ino
    except OSError:
        return set()
    found = set()
    for p in Path("/proc").iterdir():
        if not p.name.isdigit() or int(p.name) == os.getpid():
            continue
        try:
            for fd in os.listdir(p / "fd"):
                if os.readlink(p / "fd" / fd) == "anon_inode:inotify" and watches((p / "fdinfo" / fd).read_text(), inode):
                    if "MangoHud" in (p / "maps").read_text():
                        found.add(int(p.name))
                    break
        except OSError:          # another user's, or gone
            continue
    return found


def flip(name, wait=1.5):
    """shows or hides the panel of the game behind that socket: its pid once it obeyed, None when it did not answer"""
    s = socket.socket(socket.AF_UNIX, socket.SOCK_STREAM)
    s.settimeout(wait)
    try:
        s.connect(address(name))
        # it greets once it draws a frame; said before that, the order would be obeyed at some later moment
        if not s.recv(4096):
            return None
        s.sendall(b":hud;")
        time.sleep(0.1)
        return peer(s)
    except OSError:
        return None
    finally:
        s.close()


def address(name):
    return b"\0" + name.encode()          # an abstract one


def peer(s):
    return struct.unpack("3i", s.getsockopt(socket.SOL_SOCKET, socket.SO_PEERCRED, 12))[0]


class Hud:
    def __init__(self, state):
        self.want_file = state / "mangohud.want"
        self.panels_file = state / "mangohud.panels.json"
        self.conf = Path.home() / ".config/MangoHud/MangoHud.conf"
        self.have = self.conf.read_text() if self.conf.exists() else ""

    def want(self):
        return self.want_file.read_text()

    def settle(self):
        """every open game's panel as wanted; whether all of them are"""
        try:
            panels = json.loads(self.panels_file.read_text())
        except (OSError, ValueError):
            panels = {}
        names = socket_names(Path("/proc/net/unix").read_text())
        now = {}
        for n in names:
            pid = int(n[len(SOCKET):])
            key = f"{n} {started(pid)}"
            now[key] = panels.get(key)
        want = shown(self.want())
        ok = True
        for key in due(now, want, shown(self.have)):
            if flip(key.split()[0]) is None:
                ok = False
            else:
                now[key] = want
        self.panels_file.write_text(json.dumps(now))
        return ok

    def write(self):
        want = self.want()
        if want != self.have:
            self.conf.parent.mkdir(parents=True, exist_ok=True)
            self.conf.write_text(want)          # over itself, never replaced: the same file, for whoever watches it
            self.have = want


def inotify(*wanted):
    libc = ctypes.CDLL(None, use_errno=True)
    fd = libc.inotify_init1(os.O_NONBLOCK | os.O_CLOEXEC)
    for path, mask in wanted:
        libc.inotify_add_watch(fd, os.fsencode(path), mask)
    return fd


def main():
    state = Path(sys.argv[1])
    state.mkdir(parents=True, exist_ok=True)
    text = sys.stdin.read()
    if not text.strip():
        return "nothing on stdin"
    (state / "mangohud.want").write_text(text)          # the one that waits, if any, sees it
    lock = open(state / "mangohud.lock", "w")
    for _ in range(20):          # one that is about to leave is given the time to
        try:
            fcntl.flock(lock, fcntl.LOCK_EX | fcntl.LOCK_NB)
            break
        except BlockingIOError:
            time.sleep(0.1)
    else:
        return None
    hud = Hud(state)
    open_ = games(hud.conf)
    if not open_:
        hud.write()
        return None
    watch = inotify((hud.conf, IN_OPEN), (hud.want_file, IN_CLOSE_WRITE))
    tries = [] if hud.settle() else list(TRIES)
    while open_:
        fds = []
        for pid in open_:
            try:
                fds.append(os.pidfd_open(pid))
            except OSError:          # already gone
                pass
        ready = select.select([watch, *fds], [], [], tries.pop(0) if tries else None)[0] if len(fds) == len(open_) else []
        for f in fds:
            os.close(f)
        if watch in ready:          # another game opened, or something else is wanted
            os.read(watch, 65536)
            tries = list(TRIES)
        if hud.settle() and watch not in ready:
            tries = []
        open_ = games(hud.conf)
    hud.write()
    return None


if __name__ == "__main__":
    sys.exit(main())
