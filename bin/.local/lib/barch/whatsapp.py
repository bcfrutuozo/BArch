#!/usr/bin/env python3
"""barch-whatsapp: WhatsApp Web in a Brave Origin app window, resident in the tray like the Windows app.

The window belongs to a Brave Origin of its own (whatsapp_page.py: another data folder, so the browser never brings it
back with its session; the pictures it kept are thrown away at each start; links go to the browser). This daemon
looks after it: a StatusNotifierItem in the bar (click shows or hides, right
click has the menu, another icon with new messages), hiding = Hyprland's special:minimized workspace,
and a window closed for real is opened again, hidden, because a closed page receives no messages.
New messages come from the notification server (notifications/Notifs.qml calls Message): logged in, the
page leaves its title empty. They count until the window gets the focus.
`Quit` closes it and ends the daemon until the next login or `barch whatsapp`.

conf/rules.lua opens the window already hidden (no flash at login); the main window gets the tag "whatsapp",
which Super+C (conf/binds.lua) and the bar's minimized list (minimize/Minimized.qml) look at.
"""
import json
import os
import re
import signal
import subprocess
import sys
import time

import gi
gi.require_version("Gio", "2.0")
from gi.repository import Gio, GLib, GLibUnix  # noqa: E402

sys.path.insert(0, os.path.dirname(os.path.realpath(__file__)))        # python -I leaves the script's folder out
import whatsapp_page  # noqa: E402

CLASS = re.compile(r"web\.whatsapp\.com")
HIDDEN = "special:minimized"
TAG = "whatsapp"
LAUNCH_WAIT = 20                    # seconds Brave has to open the window before it is asked again
# the app's own green icon, not the theme's panel one (Bruno's choice), by path: the bar's Qt does not find
# Papirus by name. With new messages, a copy with a red dot
ICON = "/usr/share/icons/Papirus/64x64/apps/whatsapp.svg"
ICON_NEW = f"{os.environ.get('XDG_RUNTIME_DIR', '/tmp')}/barch-whatsapp-new.svg"
DOT = '<circle cx="50" cy="14" r="13" fill="#e53935" stroke="#ffffff" stroke-width="3"/>'
NAME = "org.barch.WhatsApp"
SNI, SNI_PATH = "org.kde.StatusNotifierItem", "/StatusNotifierItem"
MENU, MENU_PATH = "com.canonical.dbusmenu", "/MenuBar"
WATCHER = "org.kde.StatusNotifierWatcher"

XML = f"""<node>
 <interface name="{SNI}">
  <property name="Category" type="s" access="read"/><property name="Id" type="s" access="read"/>
  <property name="Title" type="s" access="read"/><property name="Status" type="s" access="read"/>
  <property name="IconName" type="s" access="read"/><property name="ItemIsMenu" type="b" access="read"/>
  <property name="ToolTip" type="(sa(iiay)ss)" access="read"/><property name="Menu" type="o" access="read"/>
  <method name="Activate"><arg type="i" direction="in"/><arg type="i" direction="in"/></method>
  <method name="SecondaryActivate"><arg type="i" direction="in"/><arg type="i" direction="in"/></method>
  <method name="ContextMenu"><arg type="i" direction="in"/><arg type="i" direction="in"/></method>
  <method name="Scroll"><arg type="i" direction="in"/><arg type="s" direction="in"/></method>
  <signal name="NewIcon"/><signal name="NewToolTip"/>
 </interface>
 <interface name="{MENU}">
  <property name="Version" type="u" access="read"/><property name="Status" type="s" access="read"/>
  <property name="TextDirection" type="s" access="read"/><property name="IconThemePath" type="as" access="read"/>
  <method name="GetLayout"><arg type="i" direction="in"/><arg type="i" direction="in"/><arg type="as" direction="in"/>
   <arg type="u" direction="out"/><arg type="(ia{{sv}}av)" direction="out"/></method>
  <method name="GetGroupProperties"><arg type="ai" direction="in"/><arg type="as" direction="in"/>
   <arg type="a(ia{{sv}})" direction="out"/></method>
  <method name="GetProperty"><arg type="i" direction="in"/><arg type="s" direction="in"/><arg type="v" direction="out"/></method>
  <method name="Event"><arg type="i" direction="in"/><arg type="s" direction="in"/><arg type="v" direction="in"/>
   <arg type="u" direction="in"/></method>
  <method name="EventGroup"><arg type="a(isvu)" direction="in"/><arg type="ai" direction="out"/></method>
  <method name="AboutToShow"><arg type="i" direction="in"/><arg type="b" direction="out"/></method>
  <method name="AboutToShowGroup"><arg type="ai" direction="in"/><arg type="ai" direction="out"/>
   <arg type="ai" direction="out"/></method>
  <signal name="LayoutUpdated"><arg type="u"/><arg type="i"/></signal>
 </interface>
 <interface name="{NAME}">
  <method name="Show"/><method name="Hide"/><method name="Toggle"/><method name="Quit"/><method name="Message"/>
  <method name="Open"><arg type="s" direction="in"/></method>
  <method name="Status"><arg type="s" direction="out"/></method>
 </interface>
</node>"""

ITEMS = {1: "Show / Hide", 2: "Reload", 3: "Quit WhatsApp"}


def log(msg):
    print(msg, flush=True)


def hypr(*args):
    try:
        r = subprocess.run(["hyprctl", *args], capture_output=True, text=True, timeout=5)
        return r.stdout
    except (OSError, subprocess.TimeoutExpired) as e:
        log(f"hyprctl {args[0]}: {e}")
        return ""


def hypr_json(what):
    try:
        return json.loads(hypr("-j", what))
    except ValueError:
        return None


def dispatch(lua):
    out = hypr("dispatch", lua).strip()
    if out != "ok":
        log(f"dispatch {lua}: {out}")


def open_link(url):
    subprocess.Popen(["uwsm", "app", "--", "xdg-open", url], stdin=subprocess.DEVNULL, stdout=subprocess.DEVNULL,
                     stderr=subprocess.DEVNULL, start_new_session=True)


class App:
    def __init__(self, bus, loop):
        self.bus, self.loop = bus, loop
        self.addr = None            # the main window, "0x..."
        self.opened = 0.0
        self.unread = 0
        self.want_show = False      # show the window as soon as it opens
        self.launching = 0          # GLib source of a pending launch
        self.asked = -LAUNCH_WAIT   # when Brave was last asked for a window that has not opened yet
        self.retry = 0              # quick deaths in a row
        self.quitting = False
        self.exit = 0
        self.page = whatsapp_page.Page(log, self.link)
        self.waited = 0             # seconds waiting for the last instance to end

    # ---------- window ----------
    def window(self):
        for c in hypr_json("clients") or []:
            if c["address"] == self.addr:
                return c
        return None

    def adopt(self, addr):
        self.addr, self.opened, self.asked = addr, time.monotonic(), -LAUNCH_WAIT
        dispatch(f'hl.dsp.window.tag({{ tag = "+{TAG}", window = "address:{addr}" }})')

    def launch(self):
        self.launching = 0
        # one request at a time: a second window logs the first one out (WhatsApp allows a single page)
        if self.addr or time.monotonic() - self.asked < LAUNCH_WAIT:
            return GLib.SOURCE_REMOVE
        self.page.close()
        pid = whatsapp_page.running()
        if pid:                                 # still closing: a start now would only hand over to it
            self.waited += 1
            if self.waited == 10:
                log(f"the last instance ({pid}) did not end by itself")
                os.kill(pid, signal.SIGTERM)
            self.launch_in(1)
            return GLib.SOURCE_REMOVE
        self.waited = 0
        self.asked = time.monotonic()
        log("opening the window")
        self.page.start()
        return GLib.SOURCE_REMOVE

    def ours(self, addr):
        """Whether a WhatsApp window is of our instance. One of the normal browser (its session from before the split)
        is closed: WhatsApp allows a single page."""
        w = next((c for c in hypr_json("clients") or [] if c["address"] == addr), None)
        if w and whatsapp_page.owner(w["pid"]):
            return True
        if w:
            log("closing a WhatsApp window of the normal browser")
            dispatch(f'hl.dsp.window.close({{ window = "address:{addr}" }})')
        return False

    def launch_in(self, seconds):
        if self.launching:
            GLib.source_remove(self.launching)
        self.launching = GLib.timeout_add(max(1, int(seconds * 1000)), self.launch)

    def show(self, addr=None):
        addr = addr or self.addr
        if not addr:
            self.want_show = True
            self.launch_in(0)
            return
        w = next((c for c in hypr_json("clients") or [] if c["address"] == addr), None)
        if w and w["workspace"]["name"].startswith("special:"):
            ws = (hypr_json("activeworkspace") or {}).get("name", "1")
            dispatch(f'hl.dsp.window.move({{ workspace = "{ws}", window = "address:{addr}" }})')
        dispatch(f'hl.dsp.focus({{ window = "address:{addr}" }})')

    def link(self, url):
        """A link clicked in a conversation: another conversation stays here, the rest is for the browser."""
        inside = whatsapp_page.into(url)
        if inside:
            self.page.goto(inside)
        else:
            open_link(url)

    def open(self, url):
        inside = whatsapp_page.into(url)
        if inside:
            self.page.goto(inside)
        else:
            log("not a conversation or an invitation: only shown")
        self.show()

    def hide(self):
        if self.addr:
            dispatch(f'hl.dsp.window.move({{ workspace = "{HIDDEN}", follow = false, window = "address:{self.addr}" }})')

    def toggle(self):
        w = self.window()
        on_screen = {m["activeWorkspace"]["name"] for m in hypr_json("monitors") or []}
        if w and w["workspace"]["name"] in on_screen:
            self.hide()
        else:
            self.show()

    def reload(self):
        # closed for real: on_event opens it again
        if self.addr:
            w = self.window()
            self.want_show = bool(w) and w["workspace"]["name"] != HIDDEN
            dispatch(f'hl.dsp.window.close({{ window = "address:{self.addr}" }})')

    def quit(self):
        self.quitting = True
        if self.addr:
            dispatch(f'hl.dsp.window.close({{ window = "address:{self.addr}" }})')
            GLib.timeout_add(3000, self.loop.quit)
        else:
            self.loop.quit()

    def status(self):
        w = self.window()
        return {"ok": True, "running": True, "window": bool(w), "unread": self.unread,
                "hidden": bool(w) and w["workspace"]["name"] == HIDDEN}

    def message(self):
        if (hypr_json("activewindow") or {}).get("address") != self.addr:
            self.set_unread(self.unread + 1)

    def on_event(self, line):
        name, _, data = line.partition(">>")
        if name == "openwindow":
            addr, _, cls = (data.split(",", 3) + ["", ""])[:3]
            if not CLASS.search(cls) or not self.ours("0x" + addr):
                return
            if self.addr:                       # a second one (a call): the rule hid it too
                self.show("0x" + addr)
                return
            self.adopt("0x" + addr)
            if self.want_show:
                self.want_show = False
                self.show()
        elif not self.addr:
            return
        elif name == "urgent" and "0x" + data == self.addr:
            self.show()                         # a notification was clicked
        elif name == "activewindowv2" and "0x" + data == self.addr:
            self.set_unread(0)
            w = self.window()
            if w and w["workspace"]["name"] == HIDDEN:
                self.show()                     # focused where it is hidden: the bar's click on a notification
        elif name == "closewindow" and "0x" + data == self.addr:
            self.addr = None
            self.set_unread(0)
            self.page.close()
            if self.quitting:
                self.loop.quit()
                return
            self.retry = self.retry + 1 if time.monotonic() - self.opened < 30 else 0
            self.launch_in(min(300, 2 ** self.retry))

    # ---------- tray ----------
    def set_unread(self, n):
        if n != self.unread:
            self.unread = n
            for sig in ("NewIcon", "NewToolTip"):
                self.bus.emit_signal(None, SNI_PATH, SNI, sig, None)

    def tooltip(self):
        return f"{self.unread} new message{'s' if self.unread != 1 else ''}" if self.unread else "No new messages"

    def item(self, i):
        return {"label": GLib.Variant("s", ITEMS[i])} if i in ITEMS else {"children-display": GLib.Variant("s", "submenu")}

    def get(self, _c, _s, _p, iface, prop):
        if iface == SNI:
            return {"Category": GLib.Variant("s", "Communications"), "Id": GLib.Variant("s", "whatsapp"),
                    "Title": GLib.Variant("s", "WhatsApp"), "Status": GLib.Variant("s", "Active"),
                    "IconName": GLib.Variant("s", ICON_NEW if self.unread else ICON),
                    "ItemIsMenu": GLib.Variant("b", False), "Menu": GLib.Variant("o", MENU_PATH),
                    "ToolTip": GLib.Variant("(sa(iiay)ss)", ("", [], "WhatsApp", self.tooltip()))}.get(prop)
        return {"Version": GLib.Variant("u", 3), "Status": GLib.Variant("s", "normal"),
                "TextDirection": GLib.Variant("s", "ltr"), "IconThemePath": GLib.Variant("as", [])}.get(prop)

    def clicked(self, i, event):
        if event == "clicked" and i in ITEMS:
            # after the reply: the menu closes first
            GLib.idle_add(lambda: ({1: self.toggle, 2: self.reload, 3: self.quit}[i](), GLib.SOURCE_REMOVE)[1])

    def call(self, _c, _s, _p, iface, method, args, inv):
        a, reply = args.unpack(), None
        if iface == MENU:
            if method == "GetLayout":
                kids = [GLib.Variant("(ia{sv}av)", (i, self.item(i), [])) for i in ITEMS] if a[0] == 0 else []
                reply = GLib.Variant("(u(ia{sv}av))", (1, (a[0], self.item(a[0]), kids)))
            elif method == "GetGroupProperties":
                reply = GLib.Variant("(a(ia{sv}))", ([(i, self.item(i)) for i in (a[0] or [0, *ITEMS]) if i == 0 or i in ITEMS],))
            elif method == "GetProperty":
                reply = GLib.Variant("(v)", (self.item(a[0]).get(a[1], GLib.Variant("s", "")),))
            elif method == "Event":
                self.clicked(a[0], a[1])
            elif method == "EventGroup":
                for e in a[0]:
                    self.clicked(e[0], e[1])
                reply = GLib.Variant("(ai)", ([],))
            elif method == "AboutToShow":
                reply = GLib.Variant("(b)", (False,))
            elif method == "AboutToShowGroup":
                reply = GLib.Variant("(aiai)", ([], []))
        elif method == "Status":
            reply = GLib.Variant("(s)", (json.dumps(self.status()),))
        elif method == "Open":
            GLib.idle_add(lambda: (self.open(a[0]), GLib.SOURCE_REMOVE)[1])
        else:
            {"Activate": self.toggle, "Toggle": self.toggle, "Show": self.show, "Hide": self.hide,
             "Quit": self.quit, "Message": self.message}.get(method, lambda: None)()
        inv.return_value(reply)

    def register(self, *_):
        self.bus.call(WATCHER, "/StatusNotifierWatcher", WATCHER, "RegisterStatusNotifierItem",
                      GLib.Variant("(s)", (self.bus.get_unique_name(),)), None, Gio.DBusCallFlags.NONE, -1, None, None)

    # ---------- start ----------
    def lost(self, why):
        log(why)
        self.exit = 1
        self.loop.quit()

    def read(self, stream, res=None):
        if res is not None:
            try:
                line, _ = stream.read_line_finish_utf8(res)
            except GLib.Error as e:             # a title that is not UTF-8 is not worth dying for
                log(f"socket2: {e.message}")
                line = ""
            if line is None:
                return self.lost("Hyprland's socket closed")
            self.on_event(line)
        stream.read_line_async(GLib.PRIORITY_DEFAULT, None, self.read)

    def start(self):
        with open(ICON, encoding="utf-8") as src, open(ICON_NEW, "w", encoding="utf-8") as dst:
            dst.write(src.read().replace("</svg>", DOT + "</svg>"))
        path = f"{os.environ['XDG_RUNTIME_DIR']}/hypr/{os.environ['HYPRLAND_INSTANCE_SIGNATURE']}/.socket2.sock"
        self.conn = Gio.SocketClient().connect(Gio.UnixSocketAddress.new(path), None)
        self.read(Gio.DataInputStream.new(self.conn.get_input_stream()))
        node = Gio.DBusNodeInfo.new_for_xml(XML)
        for path, iface in ((SNI_PATH, SNI), (MENU_PATH, MENU), (SNI_PATH, NAME)):
            self.bus.register_object(path, node.lookup_interface(iface), self.call, self.get, None)
        # the bar is the watcher: registered again each time it restarts
        Gio.bus_watch_name_on_connection(self.bus, WATCHER, Gio.BusNameWatcherFlags.NONE, self.register, None)
        for c in hypr_json("clients") or []:
            if CLASS.search(c["class"]):        # ours, from a daemon that died, is ending: launch() waits for it
                self.ours(c["address"])
        self.launch_in(0)


def main():
    loop = GLib.MainLoop()
    app = App(Gio.bus_get_sync(Gio.BusType.SESSION), loop)
    app.start()
    # the name last: whoever waits for it (barch whatsapp) finds everything answering
    Gio.bus_own_name_on_connection(app.bus, NAME, Gio.BusNameOwnerFlags.DO_NOT_QUEUE, None,
                                   lambda *_: app.lost("already running"))
    GLibUnix.signal_add(GLib.PRIORITY_DEFAULT, signal.SIGTERM, loop.quit)
    loop.run()
    app.page.close()
    sys.exit(app.exit)


if __name__ == "__main__":
    main()
