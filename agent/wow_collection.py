#!/usr/bin/env python3
"""What the BArch Export addon keeps of the account and of each character, for the Armory's Collection and My week tabs.

    wow_collection.py show       the mounts still to drop and who can try them this week, the achievements nearly done, and
                                 each character's week (Great Vault, raids, keystone, quests, capped currencies), as JSON
    wow_collection.py vault      only what is left of the week, for `barch armory vault` and the notice before the reset

It reads the addon's file, which the game writes at /reload and at logout: never the game itself. Pure up to "from the disk";
tests in agent/tests/test_wow_collection.py.
"""
from __future__ import annotations

import collections
import json
import re
import sys
import time
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))       # python3 -I leaves it out
import wow_place  # noqa: E402

FILES = "WTF/Account/*/SavedVariables/BArchExport.lua"
SOURCES = {1: "Drop", 2: "Quest", 3: "Vendor", 4: "Profession", 5: "Pet battle", 6: "Achievement", 7: "World event", 8: "Promotion", 9: "Trading card game", 10: "Shop",
           11: "Discovery", 12: "Trading Post"}
GONE = {8, 9, 10}                                # not earned by playing
ROWS = [(3, "Raids"), (1, "Dungeons"), (6, "World"), (2, "PvP")]                    # the Great Vault's, by the game's number
DIFFICULTY = {14: "Normal", 15: "Heroic", 16: "Mythic", 17: "Raid Finder", 1: "Normal", 2: "Heroic", 23: "Mythic", 3: "10", 4: "25", 5: "10 Heroic", 6: "25 Heroic", 7: "Raid Finder",
              9: "40", 24: "Timewalking", 33: "Timewalking"}
LOW = 10                                         # levels under the highest character: too low to farm


# ---- the game's file ----

TOKEN = re.compile(r'\s+|--[^\n]*|("(?:[^"\\]|\\.)*")|(-?(?:0x[0-9a-fA-F]+|\d+\.?\d*(?:[eE][+-]?\d+)?))|([A-Za-z_]\w*)|([{}\[\]=,;])', re.S)
ESCAPE = {"n": "\n", "t": "\t", "r": "\r", "\n": "\n"}


def tokens(text: str):
    at = 0
    while at < len(text):
        m = TOKEN.match(text, at)
        if not m:
            raise ValueError(f"unexpected {text[at:at + 20]!r} in the addon's file")
        at = m.end()
        if m[1]:
            yield "value", re.sub(r"\\(\d{1,3}|.)", lambda e: chr(int(e[1])) if e[1].isdigit() else ESCAPE.get(e[1], e[1]), m[1][1:-1], flags=re.S)
        elif m[2]:
            n = float(m[2]) if re.search(r"[.eE]", m[2]) and "x" not in m[2] else int(m[2], 0) if "x" in m[2] else int(m[2])
            yield "value", n
        elif m[3]:
            yield ("value", {"true": True, "false": False, "nil": None}[m[3]]) if m[3] in ("true", "false", "nil") else ("name", m[3])
        elif m[4]:
            yield "mark", m[4]


def read_lua(text: str) -> dict:
    """The saved variables of an addon: {variable: value}. A table numbered from 1 is a list."""
    line = collections.deque(tokens(text))

    def value():
        kind, v = line.popleft()
        if (kind, v) != ("mark", "{"):
            return v
        keyed, listed = {}, []
        while line[0] != ("mark", "}"):
            if line[0] == ("mark", "["):
                line.popleft()
                k = line.popleft()[1]
                line.popleft()                                    # ]
                line.popleft()                                    # =
                keyed[k] = value()
            elif line[0][0] == "name" and line[1] == ("mark", "="):
                k = line.popleft()[1]
                line.popleft()
                keyed[k] = value()
            else:
                listed.append(value())
            if line[0] in (("mark", ","), ("mark", ";")):
                line.popleft()
        line.popleft()
        if not keyed:
            return listed
        if not listed and set(keyed) == set(range(1, len(keyed) + 1)):
            return [keyed[i] for i in range(1, len(keyed) + 1)]
        return {**dict(enumerate(listed, 1)), **keyed}

    out = {}
    try:
        while line:
            _, name = line.popleft()
            line.popleft()
            out[name] = value()
    except IndexError:
        raise ValueError("the addon's file ends too soon") from None
    return out


def listed(v) -> list:
    """An empty table does not say whether it was a list."""
    return v if isinstance(v, list) else []


# ---- mounts ----

def plain(text: str) -> str:
    text = re.sub(r"\|T.*?\|t|\|A.*?\|a|\|H.*?\|h|\|h", "", text)
    return re.sub(r"\|c(?:[0-9a-fA-F]{8}|n\w+:)|\|r", "", text).replace("|n", "\n")


def where(text: str) -> dict[str, str]:
    """"Drop: Attumen|nZone: Karazhan" -> {"Drop": "Attumen", "Zone": "Karazhan"}."""
    out: dict[str, str] = {}
    for line in plain(text or "").splitlines():
        k, colon, v = line.partition(":")
        if colon and k.strip() and v.strip():
            out.setdefault(k.strip(), v.strip())
        elif line.strip():
            out.setdefault("", line.strip())
    return out


def same(a: str, b: str) -> bool:
    """The same place or boss under two spellings: "The Lich King" and "Lich King", "Ulduar" and "Ulduar (25)"."""
    short = lambda s: re.sub(r"[^a-z0-9 ]", "", re.sub(r"\(.*?\)", "", s.lower())).removeprefix("the ").strip()        # noqa: E731
    return bool(short(a)) and short(a) == short(b)


def locked(c: dict, place: str, boss: str, now: float, note: str = "") -> list[str]:
    """In which difficulties this character already did the boss, until the next reset. note: the difficulty the mount asks
    for; in the raids of today each difficulty is locked by itself, so another one does not count."""
    out = []
    for l in listed(c.get("lockouts")):
        if l["reset"] <= now:
            continue
        level = DIFFICULTY.get(l.get("difficulty")) if l.get("difficulty") in (14, 15, 16, 17) else None
        if level and any(d in note for d in ("Normal", "Heroic", "Mythic")) and level not in note:
            continue
        dead = listed(l.get("dead"))
        if (l.get("world") and same(l["name"], boss)) or (same(l["name"], place) and (any(same(d, boss) for d in dead) or len(dead) >= l["bosses"] > 0)):
            out.append(l.get("level") or DIFFICULTY.get(l.get("difficulty"), "done"))
    return out


def farm(d: dict, now: float) -> dict:
    """{places: the raids and dungeons with mounts to drop, others: by source}. An ident is Realm/Name."""
    people = d.get("characters") or {}
    top = max((c.get("level", 0) for c in people.values()), default=0)
    able = {k: c for k, c in people.items() if c.get("level", 0) >= top - LOW}
    sides = {{"Horde": 0, "Alliance": 1}.get(c.get("faction")) for c in people.values()}
    known = listed(d.get("instances"))
    newest = max((i["tier"] for i in known), default=0)
    places: dict[str, dict] = {}
    others: dict[str, list] = collections.defaultdict(list)
    for m in listed(d.get("mounts")):
        if m.get("faction") is not None and m["faction"] not in sides:
            continue
        w = where(m.get("source", ""))
        zone, boss = w.get("Zone") or w.get("Location") or "", w.get("Drop", "")
        inside = next((i for i in known if same(i["name"], zone) or (boss and same(i["name"], boss))), None)
        one = {"id": m["id"], "spell": m.get("spell", 0), "name": m["name"]}
        if m.get("kind") == 1 and inside:
            p = places.setdefault(inside["name"], {"name": inside["name"], "raid": inside["raid"], "tier": inside["tier"], "current": inside["tier"] >= newest, "mounts": []})
            tried = [{"who": k.split("/")[1], "done": locked(c, inside["name"], boss, now, w.get("Difficulty", ""))} for k, c in able.items()]
            p["mounts"].append({**one, "boss": boss, "note": w.get("Difficulty", ""), "open": [t["who"] for t in tried if not t["done"]],
                                "done": [f"{t['who']} ({', '.join(t['done'])})" for t in tried if t["done"]]})
        elif m.get("kind") not in GONE:
            words = ", ".join(f"{k}: {v}" if k else v for k, v in w.items() if k not in ("Cost",))
            others[SOURCES.get(m.get("kind"), "Other")].append({**one, "how": words, "cost": w.get("Cost", "")})
    order = sorted(places.values(), key=lambda p: (not any(m["open"] for m in p["mounts"]), p["current"], not p["raid"], -len(p["mounts"]), p["name"]))
    return {"places": order, "others": [{"source": k, "mounts": sorted(v, key=lambda m: m["name"])} for k, v in sorted(others.items(), key=lambda x: -len(x[1]))]}


def nearly(d: dict, most: int = 80) -> list[dict]:
    """The achievements closest to done; those that give something come up a little."""
    rows = [{**a, "missing": listed(a.get("missing")), "reward": a.get("reward", ""), "percent": min(99, int(100 * a["progress"]))} for a in listed(d.get("achievements"))]
    return sorted(rows, key=lambda a: -(a["progress"] + (0.1 if a["reward"] else 0)))[:most]


# ---- the week ----

def week(who: str, c: dict, now: float) -> dict:
    """One character's week. After a reset it did not log in for, what is kept is the week before's."""
    realm, name = who.split("/", 1)
    old = c.get("reset", 0) <= now
    rows = []
    for kind, label in ROWS:
        slots = sorted((a for a in listed(c.get("vault")) if a.get("type") == kind), key=lambda a: a["threshold"])
        if not slots:
            continue
        have = 0 if old else max(a["progress"] for a in slots)
        rows.append({"name": label, "slots": [{"need": a["threshold"], "have": min(have, a["threshold"]), "open": have >= a["threshold"], "ilvl": 0 if old else a.get("ilvl", 0)} for a in slots]})
    open_ = sum(s["open"] for r in rows for s in r["slots"])
    filled = any(a["progress"] >= a["threshold"] for a in listed(c.get("vault")))
    nearest = [{"row": r["name"], "left": s["need"] - s["have"], "need": s["need"]} for r in rows for s in [next((s for s in r["slots"] if not s["open"]), None)] if s]
    return {"id": who, "name": name, "realm": realm, "class": c.get("class", ""), "level": c.get("level", 0), "at": c.get("at", 0), "old": old,
            "waiting": bool(c.get("waiting")) or (old and filled), "vault": rows, "open": open_, "slots": sum(len(r["slots"]) for r in rows), "nearest": sorted(nearest, key=lambda n: n["left"]),
            "key": None if old else c.get("key"), "raids": [{"name": l["name"], "level": l.get("level") or "", "done": len(listed(l.get("dead"))), "of": l["bosses"]}
                                                          for l in listed(c.get("lockouts")) if l["reset"] > now and l.get("raid")],
            "quests": [] if old else [{"name": q["name"], "todo": listed(q.get("todo")), "ready": bool(q.get("ready"))} for q in listed(c.get("quests"))],
            "done": [] if old else listed(c.get("done")),
            "currencies": [{"name": k["name"], "earned": k["earned"], "cap": k["cap"], "weekly": k["weekly"]} for k in listed(c.get("currencies"))
                           if k["earned"] < k["cap"] and not (old and k["weekly"])]}


def weeks(d: dict, now: float) -> list[dict]:
    people = d.get("characters") or {}
    top = max((c.get("level", 0) for c in people.values()), default=0)
    return sorted((week(k, c, now) for k, c in people.items() if c.get("level", 0) >= top), key=lambda c: -c["at"])


def next_reset(d: dict, now: float) -> float:
    """When the game resets next, from what the characters saw; 0 when none did."""
    at = max((c.get("reset", 0) for c in (d.get("characters") or {}).values()), default=0)
    while 0 < at <= now:
        at += 7 * 86400
    return at


def notice(d: dict, now: float, before: float) -> dict | None:
    """What to say when the reset is closer than `before` seconds: {reset, text}. Only of who played this week."""
    at = next_reset(d, now)
    if not at or at - now > before:
        return None
    lines = [t for c in weeks(d, now) if not c["old"] and (t := left(c))]
    return {"reset": int(at), "text": "\n".join(lines)} if lines else None


def left(c: dict) -> str:
    """What a character still has to do, in a line; empty when there is nothing to say."""
    out = []
    if c["waiting"]:
        out.append("last week's vault is not opened")
    if c["slots"]:
        if c["open"] == 0:
            out.append("the vault has no reward yet")
        elif c["nearest"]:
            n = c["nearest"][0]
            out.append(f"{c['open']} of {c['slots']} vault rewards, {n['left']} more in {n['row']} opens another")
    ready = sum(q["ready"] for q in c["quests"])
    if ready:
        out.append(f"{ready} weekly quest{'s' if ready > 1 else ''} to hand in")
    return f"{c['name']}: " + "; ".join(out) if out else ""


def told(d: dict, now: float) -> dict:
    """Everything the two tabs show."""
    if not d:
        return {"ok": True, "ready": False}
    return {"ok": True, "ready": True, "at": d.get("at", 0), "have": d.get("mountsHave", 0), "missing": len(listed(d.get("mounts"))), "scanned": "mounts" in d,
            **farm(d, now), "nearly": nearly(d), "characters": weeks(d, now), "errors": d.get("errors") if isinstance(d.get("errors"), dict) else {}}


# ---- from the disk ----

def data() -> dict:
    """The addon's newest file (each account of the game has its own)."""
    found = sorted(Path(wow_place.game_dir()).glob(FILES), key=lambda p: p.stat().st_mtime, reverse=True)
    for f in found:
        d = read_lua(f.read_text(encoding="utf-8", errors="replace")).get("BArchCollectionDB")
        if d:
            return d
    return {}


def main(argv: list[str]) -> int:
    sys.stdout.reconfigure(encoding="utf-8")               # a pipe on Windows is cp1252
    what = argv[0] if len(argv) == 1 else ""
    if what not in ("show", "vault"):
        print(__doc__, file=sys.stderr)
        return 2
    try:
        d, now = data(), time.time()
        if what == "show":
            files = sorted(Path(wow_place.game_dir()).glob(FILES), key=lambda p: p.stat().st_mtime)
            out = {**told(d, now), "file": files[-1].as_posix() if files else ""}       # the window follows it
        elif not d:
            out = {"ok": False, "error": "nothing from the addon yet: barch armory addon, then log in and out of the game"}
        else:
            people = weeks(d, now)
            out = {"ok": True, "characters": people, "left": [t for t in map(left, people) if t]}
    except (OSError, ValueError, KeyError, TypeError) as e:
        out = {"ok": False, "error": f"the addon's file could not be read: {type(e).__name__}: {e}"}
    print(json.dumps(out, ensure_ascii=False))
    return 0 if out["ok"] else 1


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
