#!/usr/bin/env python3
"""Types the text of stdin in the focused window, in small bursts: python3 typist.py < text

wtype waits 4 ms on every key (1.3 s for 300 characters). This speaks the same Wayland protocol
(zwp_virtual_keyboard_v1) without a library and sends CHUNK characters every PAUSE seconds, what
control/dictation does on Windows with SendInput: fast, and the text still runs across the screen.
The keymap is made for the text, one key per different character, so the layout does not matter.

A letter typed while Super, Ctrl or Alt is down is a shortcut, so it waits for them to go up, before the first
character and between bursts (Hyprland knows: conf/held.lua). Exit 3: one stayed down for HELD_MAX, nothing or
only a part was typed.
"""
import os
import socket
import struct
import sys
import time

CHUNK = 8                       # small bursts: some apps drop characters otherwise
PAUSE = 0.008
MAX_KEYS = 240                  # xkb keycodes end at 255
HELD_MAX = 5.0                  # s with a modifier down before giving up
MANAGER = "zwp_virtual_keyboard_manager_v1"


class Held(Exception):
    """Super, Ctrl or Alt did not go up."""


def held() -> bool:
    """Is Super, Ctrl or Alt down? No when Hyprland cannot say."""
    try:
        path = os.path.join(os.environ["XDG_RUNTIME_DIR"], "hypr", os.environ["HYPRLAND_INSTANCE_SIGNATURE"], ".socket.sock")
        with socket.socket(socket.AF_UNIX, socket.SOCK_STREAM) as s:
            s.settimeout(1)
            s.connect(path)
            s.sendall(b"/repl return BArch.held()")
            answer = s.recv(256).decode(errors="replace").strip()
        return answer.isdigit() and int(answer) > 0
    except (OSError, KeyError):
        return False


def wait_released(most: float = HELD_MAX):
    end = time.monotonic() + most
    while held():
        if time.monotonic() >= end:
            raise Held
        time.sleep(0.02)


def keymap(chars: list[str]) -> bytes:
    codes = "".join(f"<K{i}> = {i + 8};\n" for i in range(1, len(chars) + 1))
    keys = "".join(f"key <K{i}> {{ [ U{ord(c):04X} ] }};\n" for i, c in enumerate(chars, 1))
    return (f'xkb_keymap {{\nxkb_keycodes "barch" {{\nminimum = 8;\nmaximum = {len(chars) + 9};\n{codes}}};\n'
            'xkb_types "barch" { include "complete" };\nxkb_compatibility "barch" { include "complete" };\n'
            f'xkb_symbols "barch" {{\n{keys}}};\n}};\n').encode() + b"\0"


def batches(text: str):
    """The text in runs that fit one keymap each (nearly always a single one)."""
    run, seen = [], {}
    for c in text:
        if not c.isprintable():
            c = " "
        if c not in seen and len(seen) == MAX_KEYS:
            yield run, list(seen)
            run, seen = [], {}
        seen.setdefault(c, len(seen) + 1)
        run.append(seen[c])
    if run:
        yield run, list(seen)


def string(s: str) -> bytes:
    b = s.encode() + b"\0"
    return struct.pack("=I", len(b)) + b + b"\0" * (-len(b) % 4)


class Wayland:
    def __init__(self):
        name = os.environ.get("WAYLAND_DISPLAY", "wayland-0")
        self.sock = socket.socket(socket.AF_UNIX, socket.SOCK_STREAM)
        self.sock.settimeout(5)
        self.sock.connect(os.path.join(os.environ["XDG_RUNTIME_DIR"], name))     # an absolute name wins the join
        self.last, self.buf, self.names = 1, b"", {}

    def new(self) -> int:
        self.last += 1
        return self.last

    @staticmethod
    def message(obj: int, op: int, args: bytes = b"") -> bytes:
        return struct.pack("=II", obj, (8 + len(args)) << 16 | op) + args

    def send(self, obj: int, op: int, args: bytes = b"", fd: int | None = None):
        data = self.message(obj, op, args)
        if fd is None:
            self.sock.sendall(data)
        else:
            socket.send_fds(self.sock, [data], [fd])

    def sync(self, registry: int = 0):
        """Wait until the compositor has handled everything sent."""
        done = self.new()
        self.send(1, 0, struct.pack("=I", done))
        while True:
            while len(self.buf) < 8 or len(self.buf) < struct.unpack_from("=I", self.buf, 4)[0] >> 16:
                data = self.sock.recv(65536)
                if not data:
                    raise OSError("the compositor closed the connection")
                self.buf += data
            obj, word = struct.unpack_from("=II", self.buf)
            body, self.buf = self.buf[8:word >> 16], self.buf[word >> 16:]
            if obj == 1 and word & 0xFFFF == 0:                     # wl_display.error
                raise OSError("wayland: " + body[12:].split(b"\0")[0].decode(errors="replace"))
            if obj == registry and word & 0xFFFF == 0:              # wl_registry.global
                name, size = struct.unpack_from("=II", body)
                self.names.setdefault(body[8:8 + size - 1].decode(), name)
            if obj == done:
                return


def type_text(text: str):
    wait_released()
    w = Wayland()
    registry = w.new()
    w.send(1, 1, struct.pack("=I", registry))
    w.sync(registry)
    if MANAGER not in w.names or "wl_seat" not in w.names:
        raise OSError(f"the compositor has no {MANAGER}")
    seat, manager, kbd = w.new(), w.new(), w.new()
    for iface, obj in (("wl_seat", seat), (MANAGER, manager)):
        w.send(registry, 0, struct.pack("=I", w.names[iface]) + string(iface) + struct.pack("=II", 1, obj))
    w.send(manager, 0, struct.pack("=II", seat, kbd))
    start = time.monotonic()
    for run, chars in batches(text):
        data = keymap(chars)
        fd = os.memfd_create("barch-keymap")
        os.write(fd, data)
        w.send(kbd, 0, struct.pack("=II", 1, len(data)), fd)
        os.close(fd)
        w.send(kbd, 2, struct.pack("=IIII", 0, 0, 0, 0))
        w.sync()
        for p in range(0, len(run), CHUNK):
            wait_released()
            now = int((time.monotonic() - start) * 1000)
            w.sock.sendall(b"".join(w.message(kbd, 1, struct.pack("=III", now, k, state))
                                    for k in run[p:p + CHUNK] for state in (1, 0)))
            time.sleep(PAUSE)
        w.sync()
        time.sleep(0.02)            # apps read the last keys with this keymap before it changes or goes away
    w.send(kbd, 3)
    w.sync()


if __name__ == "__main__":
    try:
        type_text(sys.stdin.buffer.read().decode())
    except Held:
        print("typist: Super, Ctrl or Alt is still down", file=sys.stderr)
        sys.exit(3)
    except (OSError, KeyError) as e:
        sys.exit(f"typist: {e}")
