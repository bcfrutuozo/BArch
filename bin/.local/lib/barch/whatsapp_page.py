"""The Brave Origin instance that is WhatsApp's alone, for whatsapp.py: its own data folder, so the browser knows nothing
of it (it used to bring the window back with its own session) and neither closes the other.

The daemon holds the instance by Chromium's debugging pipe (two descriptors, no port anyone else could reach) for two things:
  * at each start, before WhatsApp loads, the pictures it kept are thrown away, so what shows is what the server still
    gives: who blocked you has no photo any more. The browser's cache is a folder; WhatsApp's own notes of the profile
    photos (`profile-pic-thumb`) and its media cache are emptied from a blank page of the same address, where nothing of
    WhatsApp is running. The login and the conversations are in the same database and are not touched;
  * a link clicked in a conversation opens in the normal browser.
When the pipe closes the instance ends, so it never outlives the daemon.
"""
import base64
import json
import os
import re
import shutil
import subprocess
from pathlib import Path
from urllib.parse import parse_qs, urlencode, urlsplit

from gi.repository import GLib

URL = "https://web.whatsapp.com/"
HOST = "web.whatsapp.com"
BLANK = URL + "barch-blank"         # answered here, never by the server
# out of ~/.config, or Chromium would put the cache in ~/.cache
DATA = Path(os.environ.get("BARCH_WHATSAPP_DATA") or Path.home() / ".local/share/barch/whatsapp")

BROWSER = Path.home() / ".config/BraveSoftware/Brave-Origin/Local State"

CLEAN = """(async () => {
  const done = [], wait = r => new Promise((ok, no) => {
    r.onsuccess = () => ok(r.result); r.onerror = () => no(r.error); r.onblocked = () => no(new Error("blocked")) })
  const work = async () => {
    for (const name of await caches.keys())
      if (name.startsWith("lru-media") && await caches.delete(name)) done.push(name)
    for (const { name } of await indexedDB.databases()) {
      if (name.startsWith("lru-media")) { await wait(indexedDB.deleteDatabase(name)); done.push(name) }
      if (name !== "model-storage") continue
      const db = await wait(indexedDB.open(name))
      if (db.objectStoreNames.contains("profile-pic-thumb")) {
        const store = db.transaction("profile-pic-thumb", "readwrite").objectStore("profile-pic-thumb")
        const n = await wait(store.count())
        await wait(store.clear())
        done.push("profile-pic-thumb: " + n)
      }
      db.close()
    }
  }
  try { await Promise.race([work(), new Promise((_, no) => setTimeout(() => no(new Error("too slow")), 8000))]) }
  catch (e) { done.push("error: " + (e && e.message || e)) }
  return done.join(", ")
})()"""

# in a world of its own: the page sees neither this nor barchOpen
LINKS = """for (const kind of ["click", "auxclick"]) addEventListener(kind, e => {
  if (e.button > 1) return
  const a = e.composedPath().find(n => n.tagName === "A" && n.href)
  if (!a || !/^https?:$/.test(a.protocol) || a.hostname === "web.whatsapp.com" || a.hasAttribute("download")) return
  e.preventDefault(); e.stopImmediatePropagation()
  barchOpen(a.href)
}, true)"""


def external(url):
    """An address for the normal browser: a web page that is not WhatsApp's own."""
    try:
        u = urlsplit(url)
        return u.scheme in ("http", "https") and bool(u.hostname) and u.hostname != HOST
    except ValueError:
        return False


def into(url):
    """The address in WhatsApp Web of a link to a conversation or a group invitation: `whatsapp://` (what WhatsApp's pages ask
    the system for), wa.me, api. and chat.whatsapp.com. None for anything else. Built again from the number, the text and
    the code alone; the text is only written in the box, sending it is the user's."""
    try:
        u = urlsplit(url)
        host, path = u.hostname or "", u.path.strip("/")
        q = {k: v[0] for k, v in parse_qs(u.query).items()}
    except ValueError:
        return None
    if u.scheme == "whatsapp":
        what = host
    elif u.scheme not in ("http", "https"):
        return None
    elif host == "wa.me" and re.fullmatch(r"\+?\d*", path):
        what, q["phone"] = "send", path
    elif host == "chat.whatsapp.com" and "/" not in path:
        what, q["code"] = "chat", path
    elif host in ("api.whatsapp.com", HOST):
        what = path
    else:
        return None
    if what == "send":
        args = {"phone": re.sub(r"\D", "", q.get("phone", "")), "text": q.get("text", "")}
        args = {k: v for k, v in args.items() if v}
        return f"{URL}send?{urlencode(args)}" if args else None
    if what in ("chat", "accept") and re.fullmatch(r"[A-Za-z0-9_-]{10,64}", q.get("code", "")):
        return f"{URL}accept?code={q['code']}"
    return None


def owner(pid):
    """Whether this process is our instance (and not the user's browser)."""
    try:
        return ours(Path(f"/proc/{pid}/cmdline").read_bytes())
    except OSError:
        return False


def ours(cmdline):
    # Chromium writes its own command line again, with spaces where the zeros were
    return f" --user-data-dir={DATA} ".encode() in cmdline.replace(b"\0", b" ") + b" "


def running():
    """The pid of our instance, 0 when there is none: a second start would only hand over to it and leave."""
    try:
        pid = int(os.readlink(DATA / "SingletonLock").rsplit("-", 1)[1])
    except (OSError, ValueError, IndexError):
        return 0
    return pid if owner(pid) else 0


def prepare():
    """The folder before a start: made once (notifications already allowed), its cache emptied always."""
    prefs = DATA / "Default/Preferences"
    if not prefs.exists():
        prefs.parent.mkdir(parents=True, exist_ok=True)
        DATA.chmod(0o700)
        prefs.write_text(json.dumps({
            "profile": {"content_settings": {"exceptions": {"notifications": {f"https://{HOST}:443,*": {"setting": 1}}}}},
            "brave": {"has_seen_brave_welcome_page": True}}))
        # Brave Origin opens a page of its own in a new folder until its free tier on Linux is accepted: the answer
        # already given in the normal browser, if it was
        try:
            free = json.loads(BROWSER.read_text())["brave"]["origin"]["free_tier_accepted"] is True
        except (OSError, ValueError, KeyError, TypeError):
            free = False
        if free:
            (DATA / "Local State").write_text(json.dumps({"brave": {"origin": {"free_tier_accepted": True}}}))
    for name in ("Cache", "Media Cache"):
        shutil.rmtree(DATA / "Default" / name, ignore_errors=True)


class Page:
    def __init__(self, log, open_link, args=()):
        self.log, self.open_link, self.args = log, open_link, list(args)
        self.proc = None
        self.fds = []
        self.sources = []
        self.ready = False
        self.next = URL

    def goto(self, url):
        """Opens a conversation (into()); before the page is there, it is where the page starts."""
        if self.fds and self.ready:
            self.send("Page.navigate", {"url": url}, page=True)
        else:
            self.next = url

    def start(self):
        self.close()
        prepare()
        self.buf, self.n, self.waiting = b"", 0, {}
        self.main = self.session = None
        self.ready = False
        self.handed = set()                     # windows already given to the browser
        theirs_in, self.out = os.pipe()
        self.inp, theirs_out = os.pipe()
        os.set_blocking(self.inp, False)
        self.fds = [self.out, self.inp]
        cmd = ["brave-origin", f"--app={URL}", f"--user-data-dir={DATA}", "--remote-debugging-pipe", "--no-first-run",
               "--no-default-browser-check", "--hide-crash-restore-bubble",
               # the last --disable-features wins: the one of brave-origin-flags.conf again, and ours
               "--disable-features=WaylandWpColorManagerV1,BackForwardCache", *self.args]
        # its own scope, like every app (systemd-oomd); Chromium wants the pipe on descriptors 3 and 4
        self.proc = subprocess.Popen(
            ["bash", "-c", f'exec 63<&{theirs_in} 64>&{theirs_out} && exec 3<&63 4>&64 63<&- 64>&-; exec "$@"',
             "bash", "uwsm", "app", "-a", "barch-whatsapp", "--", *cmd],
            stdin=subprocess.DEVNULL, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL,
            pass_fds=(theirs_in, theirs_out), start_new_session=True)
        os.close(theirs_in)
        os.close(theirs_out)
        self.sources = [GLib.io_add_watch(self.inp, GLib.PRIORITY_DEFAULT, GLib.IOCondition.IN | GLib.IOCondition.HUP, self.read)]
        self.send("Target.setDiscoverTargets", {"discover": True})

    def close(self, ask=True):
        """Ends the instance: Browser.close when it listens, the closed pipe otherwise."""
        if self.fds and ask:
            self.send("Browser.close")
        for s in self.sources:
            GLib.source_remove(s)
        for fd in self.fds:
            os.close(fd)
        self.sources, self.fds = [], []
        if self.proc:                           # reaped when it is done
            GLib.timeout_add_seconds(1, lambda p=self.proc: p.poll() is None)
            self.proc = None

    # ---------- the pipe ----------
    def send(self, method, params=None, then=None, page=False):
        self.n += 1
        msg = {"id": self.n, "method": method, "params": params or {}}
        if page:
            msg["sessionId"] = self.session
        if then:
            self.waiting[self.n] = then
        try:
            os.write(self.out, json.dumps(msg).encode() + b"\0")
        except OSError as e:
            self.log(f"{method}: {e}")

    def read(self, fd, _cond):
        try:
            data = os.read(fd, 1 << 20)
        except BlockingIOError:
            return True
        except OSError:
            data = b""
        if not data:                            # it ended by itself
            self.sources = []
            os.close(self.fds.pop(0))
            self.close(False)
            return False
        *messages, self.buf = (self.buf + data).split(b"\0")
        for m in messages:
            try:
                self.on(json.loads(m))
            except (ValueError, KeyError) as e:
                self.log(f"pipe: {e!r}")
            if not self.fds:
                return False
        return True

    def on(self, m):
        if "id" in m:
            then = self.waiting.pop(m["id"], None)
            if "error" in m:
                self.log(f"pipe: {m['error'].get('message')}")
            if then:
                then(m.get("result") or {})
            return
        name, p = m["method"], m.get("params") or {}
        if name in ("Target.targetCreated", "Target.targetInfoChanged"):
            self.target(p["targetInfo"])
        elif name == "Fetch.requestPaused":
            self.send("Fetch.fulfillRequest", {"requestId": p["requestId"], "responseCode": 200, "responseHeaders": [
                {"name": "Content-Type", "value": "text/html"}], "body": base64.b64encode(b"<!doctype html>").decode()}, page=True)
        elif name == "Page.frameNavigated" and p["frame"].get("url") == BLANK:
            self.send("Runtime.evaluate", {"expression": CLEAN, "awaitPromise": True, "returnByValue": True}, self.cleaned, page=True)
        elif name == "Page.frameNavigated" and p["frame"].get("url", "").startswith((URL + "send?", URL + "accept?")):
            self.log("a link opened: " + urlsplit(p["frame"]["url"]).path)      # never the number nor the text
        elif name == "Page.loadEventFired" and self.ready:
            self.send("Page.resetNavigationHistory", page=True)      # no way back to the blank page
        elif name == "Runtime.bindingCalled" and p.get("name") == "barchOpen" and external(p.get("payload", "")):
            self.open_link(p["payload"])

    def target(self, t):
        if t["type"] != "page":
            return
        if not self.main and t["url"].startswith(URL):
            self.main = t["targetId"]
            self.send("Target.attachToTarget", {"targetId": self.main, "flatten": True}, self.attached)
        elif t["targetId"] not in (self.main, *self.handed) and external(t["url"]):
            self.handed.add(t["targetId"])      # a window the page opened by itself
            self.open_link(t["url"])
            self.send("Target.closeTarget", {"targetId": t["targetId"]})

    def attached(self, r):
        self.session = r.get("sessionId")
        for method, params in (
                ("Page.enable", {}), ("Runtime.enable", {}), ("Network.enable", {}),
                ("Network.setBypassServiceWorker", {"bypass": True}),
                ("Fetch.enable", {"patterns": [{"urlPattern": BLANK}]}),
                ("Runtime.addBinding", {"name": "barchOpen", "executionContextName": "barch"}),
                ("Page.addScriptToEvaluateOnNewDocument", {"source": LINKS, "worldName": "barch"}),
                ("Page.navigate", {"url": BLANK})):
            self.send(method, params, page=True)

    def cleaned(self, r):
        self.log("pictures thrown away: " + (r.get("result", {}).get("value") or "none kept"))
        self.ready = True
        for method, params in (("Fetch.disable", {}), ("Network.setBypassServiceWorker", {"bypass": False}),
                               ("Network.disable", {}), ("Page.navigate", {"url": self.next})):
            self.send(method, params, page=True)
        self.next = URL
