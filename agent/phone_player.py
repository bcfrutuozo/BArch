#!/usr/bin/env python3
"""The music of a phone that is not BlueFerry's iPhone, as a player of this desktop (MPRIS): name, artist, album, how far, play,
pause, next and previous. The media panel shows it like any other player, while its sound is on this PC.

    phone_player.py         runs while the bar wants it (iphone/OtherPhones.qml)

BlueZ already speaks the phone's remote control (AVRCP, org.bluez.MediaPlayer1); this only passes it on, one name on the bus a
phone (org.mpris.MediaPlayer2.barch_phone_<address>). BlueZ's own mpris-proxy would show the iPhone twice and take the AirPods'
buttons. With its sound on the phone (phone.py sound off) the phone tells no song, and would leave altogether with nothing open:
then it is here with its name only, and hold() keeps it. Nothing is saved.
Its battery, signal and operator it tells only a hands-free set, which would also take its calls: so this PC is one for the second it
takes to ask, when the phone comes and every ten minutes (LINE, in the session's folder in memory, for phone.py). `metadata()`, `players()`, `wanted()` and `indicators()` are pure (agent/tests/test_phone_player.py). Linux only.
"""
from __future__ import annotations

import json
import os
import re
import socket
import sys
import threading
import time

from phone import LINE, ferry_address

BLUEZ, PLAYER, DEVICE, CONTROL = "org.bluez", "org.bluez.MediaPlayer1", "org.bluez.Device1", "org.bluez.MediaControl1"
STATUS = {"playing": "Playing", "forward-seek": "Playing", "reverse-seek": "Playing", "paused": "Paused"}
BUTTONS = ("CanGoNext", "CanGoPrevious", "CanPlay", "CanPause")
CALLS = {"Play": "Play", "Pause": "Pause", "Stop": "Stop", "Next": "Next", "Previous": "Previous"}
PATH = "/org/mpris/MediaPlayer2"
HANDS_FREE, GATEWAY = (f"0000{n}-0000-1000-8000-00805f9b34fb" for n in ("111e", "111f"))       # this side, the phone's
EVERY = 600                 # seconds between two looks at the battery
PROFILE = """<node><interface name="org.bluez.Profile1"><method name="Release"/>
<method name="NewConnection"><arg direction="in" type="o"/><arg direction="in" type="h"/><arg direction="in" type="a{sv}"/></method>
<method name="RequestDisconnection"><arg direction="in" type="o"/></method></interface></node>"""
FACE = """<node>
<interface name="org.mpris.MediaPlayer2"><method name="Raise"/><method name="Quit"/>
%s</interface>
<interface name="org.mpris.MediaPlayer2.Player">
<method name="Next"/><method name="Previous"/><method name="Pause"/><method name="PlayPause"/><method name="Stop"/><method name="Play"/>
<method name="Seek"><arg direction="in" type="x"/></method>
<method name="SetPosition"><arg direction="in" type="o"/><arg direction="in" type="x"/></method>
<signal name="Seeked"><arg type="x"/></signal>
%s</interface></node>"""
ROOT = {"CanQuit": "b", "CanRaise": "b", "HasTrackList": "b", "Identity": "s", "DesktopEntry": "s",
       "SupportedUriSchemes": "as", "SupportedMimeTypes": "as"}
PLAY = {"PlaybackStatus": "s", "Rate": "d", "MinimumRate": "d", "MaximumRate": "d", "Metadata": "a{sv}", "Volume": "d", "Position": "x",
        "CanGoNext": "b", "CanGoPrevious": "b", "CanPlay": "b", "CanPause": "b", "CanSeek": "b", "CanControl": "b"}


def wanted(objects, ferry):
    """The connected phones to show, {device path: name}: every one but BlueFerry's, which has a player already."""
    out = {}
    for path, faces in objects.items():
        d = faces.get(DEVICE) or {}
        if d.get("Connected") and d.get("Icon") == "phone" and str(d.get("Address", "")).upper() != ferry:
            out[path] = d.get("Alias") or d.get("Name") or "Phone"
    return out


def players(objects, device):
    """The path of the player the phone is on, "" with none: the one it says, else the first."""
    mine = sorted(p for p, f in objects.items() if p.startswith(device + "/") and PLAYER in f)
    said = (objects.get(device, {}).get(CONTROL) or {}).get("Player")
    return said if said in mine else mine[0] if mine else ""


def metadata(track, number):
    """MPRIS's track out of BlueZ's: {key: (type, value)}, empty when the phone tells no title."""
    if not track.get("Title"):
        return {}
    out = {"mpris:trackid": ("o", f"/org/barch/phone/track{number}"), "xesam:title": ("s", str(track["Title"]))}
    if track.get("Artist"):
        out["xesam:artist"] = ("as", [str(track["Artist"])])
    if track.get("Album"):
        out["xesam:album"] = ("s", str(track["Album"]))
    if 0 < track.get("Duration", 0) < 0xFFFFFFFF:       # all ones: the app does not know
        out["mpris:length"] = ("x", int(track["Duration"]) * 1000)
    return out


def indicators(names, values, operator=""):
    """What the phone answered to AT+CIND=?, AT+CIND? and AT+COPS?: {"battery": 0-5, "signal": 0-5, "service": 0-1, "call": 0-1, "operator"}."""
    keys = re.findall(r'\("(\w+)"', names)
    got = re.search(r"\+CIND: *([\d, ]+)", values)
    o = dict(zip(keys, (int(n) for n in re.findall(r"\d+", got[1])))) if got else {}
    out = {name: o[k] for k, name in (("battchg", "battery"), ("signal", "signal"), ("service", "service"), ("call", "call")) if k in o}
    said = re.search(r'\+COPS: *\d+,\d+,"([^"]*)"', operator)
    return out | ({"operator": said[1]} if said and said[1] else {})


def ask_line(line):
    """The hands-free set's first words, then the questions. In a call it stops at once."""
    def at(command):
        line.sendall(command.encode() + b"\r")
        got = b""
        while b"\r\nOK\r\n" not in got and b"ERROR" not in got:
            more = line.recv(1024)
            if not more or len(got) > 8192:
                raise OSError("it hung up")
            got += more
        return got.decode(errors="replace")

    line.settimeout(4)
    at("AT+BRSF=0")
    names, values = at("AT+CIND=?"), at("AT+CIND?")
    now = indicators(names, values)
    if now.get("call"):
        return now
    at("AT+CMER=3,0,0,1")
    at("AT+COPS=3,0")
    return indicators(names, values, at("AT+COPS?"))


def held(objects, ferry):
    """The addresses of the phones to keep connected: those whose sound was given back (not Trusted: see phone.py)."""
    return {objects[p][DEVICE]["Address"] for p in wanted(objects, ferry) if not objects[p][DEVICE].get("Trusted")}


def hold(address, still):
    """Keeps a phone connected while `still()`: a channel to its list of services (SDP), open and silent. The phone closes one
    left so for 30 s, so another takes its place before. Never connects a phone that left: that is asked just before."""
    line = None
    while still():
        try:
            new = socket.socket(socket.AF_BLUETOOTH, socket.SOCK_SEQPACKET, socket.BTPROTO_L2CAP)
            new.settimeout(6)
            new.connect((address, 1))
        except OSError:
            new.close()
            new = None
        if line:
            line.close()
        line = new
        for _ in range(40 if line else 2):
            if not still():
                break
            time.sleep(0.5)
    if line:
        line.close()


def main():
    import gi
    gi.require_version("Gio", "2.0")
    from gi.repository import Gio, GLib, GLibUnix

    V = GLib.Variant
    system = Gio.bus_get_sync(Gio.BusType.SYSTEM)
    address = Gio.dbus_address_get_for_bus_sync(Gio.BusType.SESSION)
    faces = Gio.DBusNodeInfo.new_for_xml(FACE % tuple(
        "".join(f'<property name="{k}" type="{t}" access="read"/>' for k, t in d.items()) for d in (ROOT, PLAY))).interfaces
    objects, shown, holding = {}, {}, set()
    line_of, asked = {}, {}         # by device: what it told as to a hands-free set, and when it was asked
    ferry = ferry_address()

    class Shown:
        """One phone on the bus: a connection of its own, since every player lives at the same path."""

        def __init__(self, device, name, player):
            self.device, self.name, self.player, self.number, self.last = device, name, player, 0, None
            self.bus = Gio.DBusConnection.new_for_address_sync(
                address, Gio.DBusConnectionFlags.AUTHENTICATION_CLIENT | Gio.DBusConnectionFlags.MESSAGE_BUS_CONNECTION)
            self.bus.set_exit_on_close(False)
            for f in faces:
                self.bus.register_object(PATH, f, self.call, self.get, None)
            self.refresh()
            Gio.bus_own_name_on_connection(self.bus, "org.mpris.MediaPlayer2.barch_phone_" + device.rsplit("dev_", 1)[-1],
                                           Gio.BusNameOwnerFlags.NONE)

        def facts(self):
            return objects.get(self.player, {}).get(PLAYER, {})

        def at(self):
            """Where the song is, in ms: always asked of BlueZ, which counts by itself."""
            if not self.player:
                return 0
            try:
                got = system.call_sync(BLUEZ, self.player, "org.freedesktop.DBus.Properties", "Get", V("(ss)", (PLAYER, "Position")),
                                       None, Gio.DBusCallFlags.NONE, 1000, None).unpack()[0]
            except GLib.Error:
                got = 0
            return 0 if got >= 0xFFFFFFFF else got

        def close(self):
            self.bus.close(None, None)

        def refresh(self):
            """Tells the desktop what changed since the last time."""
            f = self.facts()
            track = f.get("Track") or {}
            if self.last is None or track != self.last[0]:
                self.number += 1
            now = (track, STATUS.get(f.get("Status"), "Stopped"), bool(self.player))
            if now != self.last:
                self.last = now
                self.bus.emit_signal(None, PATH, "org.freedesktop.DBus.Properties", "PropertiesChanged", V("(sa{sv}as)", (
                    "org.mpris.MediaPlayer2.Player", {k: self.value(k) for k in ("PlaybackStatus", "Metadata", *BUTTONS)}, [])))

        def seeked(self, ms):
            self.bus.emit_signal(None, PATH, "org.mpris.MediaPlayer2.Player", "Seeked", V("(x)", (ms * 1000,)))

        def value(self, key):
            if key == "Metadata":
                return V("a{sv}", {k: V(*v) for k, v in metadata(self.last[0], self.number).items()})
            if key in BUTTONS:
                return V("b", bool(self.player))
            if key == "Position":
                return V("x", self.at() * 1000)
            fixed = {"PlaybackStatus": self.last[1], "Identity": self.name, "DesktopEntry": "", "SupportedUriSchemes": [],
                     "SupportedMimeTypes": [], "CanQuit": False, "CanRaise": False, "HasTrackList": False, "CanSeek": False}
            kind = {**ROOT, **PLAY}[key]
            return V(kind, fixed.get(key, 1.0 if kind == "d" else True))

        def get(self, _bus, _who, _path, _face, key):
            return self.value(key)

        def call(self, _bus, _who, _path, _face, method, _args, answer):
            if method == "PlayPause":
                method = "Pause" if self.last[1] == "Playing" else "Play"
            if method in CALLS and self.player:
                system.call(BLUEZ, self.player, PLAYER, CALLS[method], None, None, Gio.DBusCallFlags.NONE, 5000, None, None)
            answer.return_value(None)

    def settle():
        want = wanted(objects, ferry)
        for device in list(shown):
            s = shown[device]
            if want.get(device) != s.name:
                shown.pop(device).close()
        for device, name in want.items():
            player = players(objects, device)
            if device not in shown:
                shown[device] = Shown(device, name, player)
            elif shown[device].player != player:
                shown[device].player = player
                shown[device].refresh()
        for address in held(objects, ferry) - holding:
            holding.add(address)
            threading.Thread(target=keep, args=(address,), daemon=True).start()

    def keep(address):
        hold(address, lambda: address in held(dict(objects), ferry))
        holding.discard(address)

    def changed(_bus, _who, path, face, _signal, args):
        name, values, gone = args.unpack()
        if name not in (PLAYER, DEVICE, CONTROL):
            return
        have = objects.setdefault(path, {}).setdefault(name, {})
        have.update(values)
        for k in gone:
            have.pop(k, None)
        if name != PLAYER:
            settle()
            return
        for s in shown.values():
            if s.player == path:
                s.refresh()
                if "Position" in values:
                    s.seeked(values["Position"])

    def added(_bus, _who, _path, _face, _signal, args):
        path, got = args.unpack()
        objects.setdefault(path, {}).update(got)
        settle()

    def removed(_bus, _who, _path, _face, _signal, args):
        path, names = args.unpack()
        for n in names:
            objects.get(path, {}).pop(n, None)
        settle()

    # ---- battery, signal and operator ----
    def ask_all():
        now = time.monotonic()
        want = wanted(objects, ferry)
        for device in set(asked) - set(want):
            del asked[device]
            if line_of.pop(device, None):
                keep_line()
        for device in want:
            if now - asked.get(device, -EVERY) >= EVERY and GATEWAY in (objects[device][DEVICE].get("UUIDs") or []):
                asked[device] = now
                system.call(BLUEZ, device, DEVICE, "ConnectProfile", V("(s)", (GATEWAY,)), None, Gio.DBusCallFlags.NONE, 15000, None, None)
        return True

    def keep_line():
        new = LINE.with_suffix(".new")
        new.write_text(json.dumps({str(objects[d][DEVICE]["Address"]): o for d, o in line_of.items()}))
        new.replace(LINE)

    def hands_free(_bus, _who, _path, _face, method, args, answer):
        if method == "NewConnection":
            device, at, _more = args.unpack()
            fd = answer.get_message().get_unix_fd_list().get(at)            # a copy of its own
            os.set_blocking(fd, True)
            threading.Thread(target=talk, args=(device, socket.socket(fileno=fd)), daemon=True).start()
        answer.return_value(None)

    def talk(device, line):
        with line:
            try:
                got = ask_line(line)
                line.shutdown(socket.SHUT_RDWR)
            except OSError:
                return
        GLib.idle_add(told, device, got)

    def told(device, got):
        if device in asked and "battery" in got:
            line_of[device] = got
            keep_line()

    LINE.unlink(missing_ok=True)
    system.register_object("/org/barch/handsfree", Gio.DBusNodeInfo.new_for_xml(PROFILE).interfaces[0], hands_free, None, None)
    try:        # a client: it is not announced, so no phone takes this PC for a hands-free set by itself
        system.call_sync(BLUEZ, "/org/bluez", "org.bluez.ProfileManager1", "RegisterProfile", V("(osa{sv})", ("/org/barch/handsfree", HANDS_FREE, {
            "Role": V("s", "client"), "RequireAuthorization": V("b", False), "AutoConnect": V("b", False)})), None, Gio.DBusCallFlags.NONE, 5000, None)
        GLib.timeout_add_seconds(5, ask_all)
    except GLib.Error as e:
        print(f"no battery by Bluetooth: {e.message}", file=sys.stderr)

    none = Gio.DBusSignalFlags.NONE
    system.signal_subscribe(BLUEZ, "org.freedesktop.DBus.Properties", "PropertiesChanged", None, None, none, changed)
    system.signal_subscribe(BLUEZ, "org.freedesktop.DBus.ObjectManager", "InterfacesAdded", None, None, none, added)
    system.signal_subscribe(BLUEZ, "org.freedesktop.DBus.ObjectManager", "InterfacesRemoved", None, None, none, removed)
    objects.update(system.call_sync(BLUEZ, "/", "org.freedesktop.DBus.ObjectManager", "GetManagedObjects", None, None,
                                    Gio.DBusCallFlags.NONE, 5000, None).unpack()[0])
    settle()
    loop = GLib.MainLoop()
    for sig in (2, 15):
        GLibUnix.signal_add(GLib.PRIORITY_HIGH, sig, loop.quit)
    loop.run()
    LINE.unlink(missing_ok=True)
    return 0


if __name__ == "__main__":
    sys.exit(main())
