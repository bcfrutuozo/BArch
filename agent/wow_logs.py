"""The top 50 raiders of a spec, from Warcraft Logs' official API (v2), the only current source of one. It needs a key of the
user's own, free, in ~/.config/barch/warcraftlogs.json ({"id", "secret"}; `barch armory key` asks for it). Without a key the
Armory goes on as before. Only the class and the spec are asked for: never a character. Tests in agent/tests/test_wow_logs.py.
"""
from __future__ import annotations

import base64
import collections
import gzip
import json
import os
import sys
import time
import urllib.error
import urllib.parse
import urllib.request
from pathlib import Path

KEY = Path(os.environ.get("XDG_CONFIG_HOME", Path.home() / ".config")) / "barch/warcraftlogs.json"
CACHE = Path(os.environ.get("XDG_CACHE_HOME", Path.home() / ".cache")) / "barch/wow"
TOKEN = "https://www.warcraftlogs.com/oauth/token"
API = "https://www.warcraftlogs.com/api/v2/client"
KEEP_S = 24 * 3600                              # rankings move slowly, and each question costs points of the key's hour
TOP = 50
LEVELS = ((5, "Mythic"), (4, "Heroic"))
SLOT = {0: "Head", 1: "Neck", 2: "Shoulders", 4: "Chest", 5: "Waist", 6: "Legs", 7: "Feet", 8: "Wrist", 9: "Hands", 10: "Rings", 11: "Rings", 12: "Trinkets", 13: "Trinkets",
        14: "Back", 15: "Main Hand", 16: "Off Hand"}


class Refused(ValueError):
    """The key was not accepted."""


def ready() -> bool:
    return KEY.is_file()


def raid_of(zones: list[dict]) -> dict | None:
    """The season's raid: the newest zone still open that has a Mythic of raids."""
    open_ = [z for z in zones if not z.get("frozen") and z.get("encounters") and any(d["id"] == 5 for d in z.get("difficulties") or [])]
    return max(open_, key=lambda z: z["id"], default=None)


def slug(name: str) -> str:
    """"beast-mastery" -> "BeastMastery"."""
    return "".join(w.capitalize() for w in name.split("-"))


def question(bosses: list[int], cls: str, spec: str, level: int, metric: str) -> str:
    each = " ".join(f'e{int(b)}: encounter(id: {int(b)}) {{ characterRankings(className: "{slug(cls)}", specName: "{slug(spec)}", difficulty: {level}, metric: {metric}, includeCombatantInfo: true) }}'
                    for b in bosses)
    return f"{{ worldData {{ {each} }} }}"


def best_players(by_boss: list[list[dict]], most: int = TOP) -> list[dict]:
    """The first of each boss, then the second of each... each player once."""
    out, seen = [], set()
    for place in range(max(map(len, by_boss), default=0)):
        for ranks in by_boss:
            if place >= len(ranks):
                continue
            r = ranks[place]
            who = (r.get("name"), (r.get("server") or {}).get("name") if isinstance(r.get("server"), dict) else r.get("serverName"))
            if who in seen or not gear_of(r):
                continue
            seen.add(who)
            out.append(r)
            if len(out) == most:
                return out
    return out


def gear_of(r: dict) -> list[dict]:
    return r.get("gear") or (r.get("combatantInfo") or {}).get("gear") or []


def counted(players: list[dict]) -> dict:
    """{slots: {Head: [{name, id, icon, count, tag}]}, players}: the shape of wow_armory.read_murlok."""
    seen: dict[str, collections.Counter] = collections.defaultdict(collections.Counter)
    about = {}
    for p in players:
        for n, g in enumerate(gear_of(p)):
            slot = SLOT.get(g.get("slot", n))
            if not slot or not g.get("id"):
                continue
            seen[slot][g["id"]] += 1
            picture = str(g.get("icon") or "").rsplit(".", 1)[0]
            about[g["id"]] = {"name": g.get("name") or "", "id": int(g["id"]), "icon": f"https://wow.zamimg.com/images/wow/icons/large/{picture.lower()}.jpg" if picture else ""}
    return {"players": len(players), "slots": {s: [{**about[i], "count": n, "tag": ""} for i, n in c.most_common(8)] for s, c in seen.items()}}


# ---- asking ----

def post(url: str, body: bytes, headers: dict) -> dict:
    ask = urllib.request.Request(url, data=body, headers={"User-Agent": "barch", **headers})
    with urllib.request.urlopen(ask, timeout=30) as r:                                                          # noqa: S310
        return json.loads(r.read())


def token() -> str:
    k = json.loads(KEY.read_text(encoding="utf-8"))
    basic = base64.b64encode(f"{k['id']}:{k['secret']}".encode()).decode()
    try:
        return post(TOKEN, urllib.parse.urlencode({"grant_type": "client_credentials"}).encode(), {"Authorization": f"Basic {basic}"})["access_token"]
    except urllib.error.HTTPError as e:
        if e.code in (400, 401, 403):
            raise Refused("Warcraft Logs refused the key: barch armory key") from None
        raise


def ask(bearer: str, query: str) -> dict:
    got = post(API, json.dumps({"query": query}).encode(), {"Authorization": f"Bearer {bearer}", "Content-Type": "application/json"})
    if got.get("errors"):
        raise ValueError(f"Warcraft Logs: {got['errors'][0].get('message', 'error')}")
    return got["data"]["worldData"]


def top(cls: str, spec: str, role: str, now: float | None = None) -> dict:
    """{slots, players, raid, level, at}, kept for a day; an old copy is better than none. {} without a key."""
    if not ready():
        return {}
    now = now or time.time()
    path = CACHE / f"logs-{cls}-{spec}.gz"
    old = {}
    try:
        old = json.loads(gzip.decompress(path.read_bytes()))
        if now - old["at"] < KEEP_S:
            return old
    except (OSError, ValueError, KeyError):
        pass
    try:
        bearer = token()
        raid = raid_of(ask(bearer, "{ worldData { zones { id name frozen difficulties { id } encounters { id name } } } }")["zones"])
        if not raid:
            return old
        out = {}
        for level, name in LEVELS:                             # early in a season few have done the Mythic
            got = ask(bearer, question([e["id"] for e in raid["encounters"]], cls, spec, level, "hps" if role == "healer" else "dps"))
            players = best_players([(e or {}).get("characterRankings", {}).get("rankings") or [] for e in got.values()])
            if len(players) > out.get("players", 0):
                out = {**counted(players), "raid": raid["name"], "level": name, "at": int(now)}
            if len(players) >= TOP:
                break
    except (OSError, ValueError, KeyError, TypeError, AttributeError) as e:
        print(f"wow_logs: {e}", file=sys.stderr)
        return old
    if not out:
        return old
    CACHE.mkdir(parents=True, exist_ok=True)
    tmp = path.with_suffix(f".{os.getpid()}.tmp")
    tmp.write_bytes(gzip.compress(json.dumps(out, ensure_ascii=False).encode()))
    tmp.replace(path)
    return out


if __name__ == "__main__":                                   # is the key good? asked once, by `barch armory key`
    try:
        token()
        print(json.dumps({"ok": True}))
    except (OSError, ValueError, KeyError) as e:
        print(json.dumps({"ok": False, "error": str(e)}))
        sys.exit(1)
