#!/usr/bin/env python3
"""What Spotify plays on any of the account's devices, through its Web API: the cover it shows itself, and moving the song to
the exact second (Premium), neither of which the iPhone tells or takes over Bluetooth. Used by track_cover.py and
phone_seek.py for the bar's media panel; nothing is asked of Spotify unless the phone says Spotify is what plays.

    spotify.py connect <client id>     authorize it in the browser, once (an app of one's own at developer.spotify.com,
                                       with the redirect address http://127.0.0.1:8899/callback and the Web API)
    spotify.py status                  what plays, and where
    spotify.py seek <seconds>

The keys are in ~/.config/barch/spotify.json (mode 600), never in the repo. PKCE: there is no client secret.
"""
import base64
import fcntl
import hashlib
import http.server
import json
import os
import secrets
import subprocess
import sys
import time
import urllib.error
import urllib.parse
import urllib.request
from pathlib import Path

CONFIG = Path.home() / ".config/barch/spotify.json"
PORT = 8899
REDIRECT = f"http://127.0.0.1:{PORT}/callback"
SCOPES = "user-read-playback-state user-modify-playback-state"
TOKEN = "https://accounts.spotify.com/api/token"
API = "https://api.spotify.com/v1"


class Refused(Exception):
    """Spotify said no, with what it said."""


def challenge(verifier: str) -> str:
    return base64.urlsafe_b64encode(hashlib.sha256(verifier.encode()).digest()).rstrip(b"=").decode()


def told(e: urllib.error.HTTPError) -> str:
    try:
        o = json.loads(e.read(100_000))
        err = o.get("error")
        return err.get("message", "") if isinstance(err, dict) else o.get("error_description") or str(err)
    except (OSError, ValueError, AttributeError):
        return ""


def save(conf: dict) -> None:
    CONFIG.parent.mkdir(parents=True, exist_ok=True)
    part = CONFIG.with_name(f".{CONFIG.name}.{os.getpid()}")
    with open(os.open(part, os.O_WRONLY | os.O_CREAT | os.O_TRUNC, 0o600), "w") as f:
        json.dump(conf, f, indent=2)
    part.replace(CONFIG)


def connected() -> bool:
    try:
        return bool(json.loads(CONFIG.read_text()).get("refresh"))
    except (OSError, ValueError, AttributeError):
        return False


def grant(client: str, old: str = "", **form: str) -> dict:
    data = urllib.parse.urlencode({"client_id": client, **form}).encode()
    try:
        with urllib.request.urlopen(TOKEN, data, timeout=8) as r:
            t = json.loads(r.read())
    except urllib.error.HTTPError as e:
        raise Refused(f"the authorization was refused ({e.code}): {told(e)}") from None
    return {"client": client, "access": t["access_token"], "until": time.time() + t["expires_in"] - 60, "refresh": t.get("refresh_token") or old}


def access() -> str:
    """A token that still counts. Each refresh may replace the refresh token too, so two at once must not both ask."""
    with open(CONFIG.with_name("spotify.lock"), "w") as lock:
        fcntl.flock(lock, fcntl.LOCK_EX)
        conf = json.loads(CONFIG.read_text())
        if conf["until"] < time.time():
            conf = grant(conf["client"], conf["refresh"], grant_type="refresh_token", refresh_token=conf["refresh"])
            save(conf)
        return conf["access"]


def call(method: str, path: str, **query: str) -> dict:
    url = f"{API}{path}" + ("?" + urllib.parse.urlencode(query) if query else "")
    # a PUT with nothing in it still has to say its length
    req = urllib.request.Request(url, method=method, data=b"" if method != "GET" else None, headers={"Authorization": f"Bearer {access()}"})
    try:
        with urllib.request.urlopen(req, timeout=8) as r:
            body = r.read(4_000_000)
    except urllib.error.HTTPError as e:
        raise Refused(f"Spotify refused ({e.code}): {told(e)}") from None
    try:
        return json.loads(body) if body else {}
    except ValueError:          # some of the player's answers are not JSON
        return {}


def summary(o: dict) -> dict | None:
    """What matters of GET /me/player; None when nothing plays anywhere. An episode's show stands for its album."""
    item = o.get("item")
    if not item:
        return None
    album = item.get("album") or item.get("show") or {}
    images = album.get("images") or item.get("images") or []
    return {"title": item.get("name", ""), "artist": ", ".join(a["name"] for a in item.get("artists", [])) or album.get("name", ""),
            "album": album.get("name", ""), "cover": max(images, key=lambda i: i.get("width") or 0)["url"] if images else "",
            "at": (o.get("progress_ms") or 0) / 1000, "length": (item.get("duration_ms") or 0) / 1000,
            "playing": bool(o.get("is_playing")), "device": (o.get("device") or {}).get("name", "")}


def now() -> dict | None:
    return summary(call("GET", "/me/player", additional_types="track,episode"))


def seek(seconds: float) -> None:
    call("PUT", "/me/player/seek", position_ms=str(max(0, round(seconds * 1000))))


def connect(client: str) -> int:
    verifier, state, got = secrets.token_urlsafe(64), secrets.token_urlsafe(16), {}

    class Back(http.server.BaseHTTPRequestHandler):
        def do_GET(self):
            u = urllib.parse.urlparse(self.path)
            q = {k: v[0] for k, v in urllib.parse.parse_qs(u.query).items()}
            ok = u.path == "/callback" and secrets.compare_digest(q.get("state", ""), state)
            if ok:
                got.update(q)
            said = "Spotify is connected. You can close this page." if ok and "code" in q else "Spotify was not connected."
            self.send_response(200 if ok else 400)
            self.send_header("Content-Type", "text/plain; charset=utf-8")
            self.end_headers()
            self.wfile.write(said.encode())

        def log_message(self, *a):          # the address has the code in it
            pass

    with http.server.HTTPServer(("127.0.0.1", PORT), Back) as server:
        url = "https://accounts.spotify.com/authorize?" + urllib.parse.urlencode({
            "client_id": client, "response_type": "code", "redirect_uri": REDIRECT, "scope": SCOPES, "state": state,
            "code_challenge_method": "S256", "code_challenge": challenge(verifier)})
        subprocess.Popen(["xdg-open", url], stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL, start_new_session=True)
        print("Waiting for the authorization in the browser (five minutes)...", flush=True)
        server.timeout, end = 5, time.monotonic() + 300
        while not got and time.monotonic() < end:
            server.handle_request()
    if "code" not in got:
        print(f"spotify: not authorized ({got.get('error', 'no answer')})", file=sys.stderr)
        return 1
    save(grant(client, grant_type="authorization_code", code=got["code"], redirect_uri=REDIRECT, code_verifier=verifier))
    print("connected")
    return 0


def main(argv: list[str]) -> int:
    match argv:
        case ["connect", client] if client.isalnum():
            return connect(client)
        case ["status"] if not connected():
            print("not connected: barch spotify connect <client id>")
            return 1
        case ["status"]:
            p = now()
            print("nothing plays" if not p else f"{p['artist']} - {p['title']} ({p['album']})\n{'playing' if p['playing'] else 'paused'} at "
                  f"{p['at']:.0f} of {p['length']:.0f} s on {p['device']}")
            return 0
        case ["seek", seconds]:
            seek(float(seconds))
            return 0
    print(__doc__, file=sys.stderr)
    return 2


if __name__ == "__main__":
    try:
        sys.exit(main(sys.argv[1:]))
    except (Refused, OSError, ValueError, KeyError) as e:
        print(f"spotify: {e}", file=sys.stderr)
        sys.exit(1)
