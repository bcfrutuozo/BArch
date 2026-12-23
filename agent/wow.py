#!/usr/bin/env python3
"""barch wow: World of Warcraft's own combat log (/combatlog) read after each boss fight, for the panel on the side
monitor (quickshell/wow). It only reads the text file the game writes, like Warcraft Logs: never the game itself.

    wow.py watch          follows the newest log; one JSON line per fight starting or ending (the bar runs it while
                          the game is open)
    wow.py last           the last fight, as JSON
    wow.py list           the fights kept, one line each
    wow.py arena          the last arena match, as JSON
    wow.py progress       every boss tried and every arena composition met, for the Armory's Progress tab (wow_progress.py)
    wow.py analyze FILE [NAME]   every boss fight and arena of a log, as JSON lines (nothing is kept); NAME: seen by another of the raid

While a fight runs it also tells the plan: what to press and when (wow_plan.py), again each time the log corrects it.

analyze() is pure. The advice is Retribution's, or the healers' (wow_heal.py); another spec still gets damage, deaths, pauses
and damage taken. Arenas are wow_arena.py.
"""
from __future__ import annotations

import collections
import csv
import glob
import json
import os
import re
import sys
import time
from datetime import datetime
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))       # python3 -I leaves it out
import wow_arena  # noqa: E402
import wow_heal  # noqa: E402
import wow_place  # noqa: E402
import wow_plan  # noqa: E402
from wow_specs import SPECS, pretty  # noqa: E402

LOGS = os.environ.get("BARCH_WOW_LOGS") or os.path.join(wow_place.game_dir(), "Logs")
STATE = Path(os.environ.get("XDG_STATE_HOME", Path.home() / ".local/state")) / "barch/wow"
STALE_S = 600                                  # a fight found later than this is not news
KEEP = 1000                                    # fights in history.jsonl, matches in arenas.jsonl
RET = 70

AMOUNT = {"SPELL_DAMAGE": 31, "SPELL_PERIODIC_DAMAGE": 31, "RANGE_DAMAGE": 31, "SWING_DAMAGE": 28}
NPC = ("Creature-", "Vehicle-")
AUTO = {"Crusading Strikes"}                   # a cast in the log, not a button
COOLDOWNS = {"Avenging Wrath": 60, "Divine Toll": 60, "Wake of Ashes": 30}
DEFENSIVES = {"Divine Protection", "Divine Shield", "Lay on Hands", "Shield of Vengeance"}
PLANNED = {"Avenging Wrath": "wings", "Divine Protection": "guard"}
# a combat potion; health and mana ones are not, and two have no "potion" in the name
POTION = re.compile(r"^(?!.*\b(health|healing|mana)\b).*(potion|draught)|^light.s potential$|^liquid luster$", re.I)
HOLY_POWER = "9"
DIFFICULTY = {"14": "Normal", "15": "Heroic", "16": "Mythic", "17": "LFR"}
PAUSE_S = 2.5
SHORTEST_S = 20                                # a pull called off, not a fight


def parse(line: str):
    """(seconds, fields) of a line, or None."""
    try:
        stamp, rest = line.rstrip("\r\n").split("  ", 1)
        m = re.match(r"(\d+/\d+/\d+ \d+:\d+:\d+\.\d+)", stamp)
        fields = next(csv.reader([rest]))
        return (datetime.strptime(m[1], "%m/%d/%Y %H:%M:%S.%f").timestamp(), fields) if fields else None
    except (ValueError, TypeError, StopIteration, csv.Error):
        return None


def num(v) -> float:
    try:
        return float(v)
    except (TypeError, ValueError):
        return 0.0


def owned(r: list[str], owners: dict[str, str]):
    """Learns whose pet a unit is: summoned in the log, or named in a cast's own details."""
    if r[0] == "SPELL_SUMMON" and len(r) > 5:
        owners[r[5]] = r[1]
    elif r[0] == "SPELL_CAST_SUCCESS" and len(r) > 13 and r[12] == r[1] and r[13].startswith("Player-"):
        owners[r[1]] = r[13]


def owner(guid: str, owners: dict[str, str]) -> str:
    for _ in range(4):
        if guid not in owners:
            break
        guid = owners[guid]
    return guid


def is_me(r: list[str]) -> bool:
    try:
        # COMBATANT_INFO has a number there too: only 0x... are flags (0x1 mine, 0x400 a player)
        return len(r) > 4 and r[1].startswith("Player-") and r[3].startswith("0x") and int(r[3], 16) & 0x401 == 0x401
    except ValueError:
        return False


def fighter(r: list[str]) -> tuple[int, str]:
    """(spec, team) of a COMBATANT_INFO: the spec is the number before the talents."""
    i = next((k for k, v in enumerate(r) if v.startswith("[")), 0)
    return (int(r[i - 1]) if i and r[i - 1].isdigit() else 0), r[2] if len(r) > 2 else ""


def clock(s: float) -> str:
    return f"{int(s) // 60}:{int(s) % 60:02d}"


def analyze(rows: list, owners: dict[str, str], before: dict | None = None, starts: list | None = None,
            me: str | None = None) -> dict | None:
    """rows: [(seconds, fields)] from ENCOUNTER_START to ENCOUNTER_END; before: the previous try at the same boss;
    starts: when each phase of the plan began; me: whose fight to tell, when not mine."""
    start, first = rows[0]
    end, last = rows[-1]
    length = max(1.0, end - start)
    me = me or next((r[1] for _, r in rows if is_me(r)), None)
    if me is None:
        return None
    damage, mine, took = collections.Counter(), collections.Counter(), collections.defaultdict(collections.Counter)
    casts, wasted, gained, deaths, hits, low = [], collections.Counter(), 0.0, [], [], (1.0, 0.0)
    potion, boss_hp, protected, up = False, None, [], {}
    players, raid, specs, who = set(), [], {}, ""
    for t, r in rows:
        at, kind = t - start, r[0]
        if kind == "COMBATANT_INFO":
            players.add(r[1])
            specs[r[1]] = fighter(r)[0]
        elif kind in AMOUNT and len(r) > AMOUNT[kind]:
            amount, spell = num(r[AMOUNT[kind]]), "Melee" if kind == "SWING_DAMAGE" else r[10]
            if r[5].startswith(NPC):
                src = owner(r[1], owners)
                if src.startswith("Player-"):
                    damage[src] += amount
                    if src == me:
                        mine[spell] += amount
                if kind != "SWING_DAMAGE" and r[6] == first[2] and num(r[15]) > 0:
                    boss_hp = 100 * num(r[14]) / num(r[15])
            elif r[5].startswith("Player-") and not owner(r[1], owners).startswith("Player-"):
                took[r[5]][spell] += amount
                if kind != "SWING_DAMAGE":                     # that one is the tanks'
                    raid.append((at, spell, amount))
                if r[5] == me:
                    hits.append((at, spell, amount))
                    if kind != "SWING_DAMAGE" and num(r[15]) > 0:
                        low = min(low, (num(r[14]) / num(r[15]), at))
        elif kind == "UNIT_DIED" and r[5].startswith("Player-") and r[-1] != "1":      # 1: feigned
            deaths.append({"name": r[6].split("-")[0], "at": round(at, 1), "me": r[5] == me})
        elif kind == "SPELL_ENERGIZE" and r[5] == me and r[-2] == HOLY_POWER:
            gained += num(r[-4])
            wasted[r[10]] += num(r[-3])
        elif kind in ("SPELL_CAST_SUCCESS", "SPELL_AURA_APPLIED") and len(r) > 10 and r[1] == me and POTION.search(r[10]):
            potion = True
        elif kind == "SPELL_CAST_SUCCESS" and r[1] == me and r[10] not in AUTO:
            casts.append((at, r[10]))
        if not who and kind != "COMBATANT_INFO" and r[1:2] == [me] and len(r) > 2:
            who = r[2].split("-")[0]
        if kind in ("SPELL_AURA_APPLIED", "SPELL_AURA_REMOVED") and r[5] == me and r[10] in DEFENSIVES:
            if kind.endswith("APPLIED"):
                up[r[10]] = at
            else:
                protected.append((up.pop(r[10], 0.0), at))
    protected += [(a, length) for a in up.values()]
    names = [n for n, _ in damage.most_common()]
    marks = [0.0] + [a for a, _ in casts] + [length]
    pauses = [{"at": round(a, 1), "s": round(b - a, 1)} for a, b in zip(marks, marks[1:]) if b - a > PAUSE_S]
    lost = sum(wasted.values())
    used = {n: [round(a, 1) for a, c in casts if c == n] for n in COOLDOWNS}
    kill = len(last) > 5 and last[5] == "1"
    out = {
        "who": who, "spec": specs.get(me, 0), "boss": first[2], "difficulty": DIFFICULTY.get(first[3], first[3]), "start": int(start), "seconds": round(length),
        "kill": kill, "boss_hp": 0 if kill else round(boss_hp) if boss_hp is not None else None,
        "try": (before["try"] + 1) if before else 1,
        "dps": round(damage[me] / length), "rank": names.index(me) + 1 if me in names else 0,
        "players": len(players) or len(names),
        "holy_power": {"gained": int(gained), "wasted": int(lost), "pct": round(100 * lost / (gained + lost)) if gained + lost else None,
                       "by": {k: int(v) for k, v in wasted.most_common(3) if v}},
        "cooldowns": [{"name": n, "used": len(v), "max": int(max(0, length - 3) // COOLDOWNS[n]) + 1}
                      for n, v in used.items() if v],
        "potion": potion,
        "defensives": [{"name": n, "at": round(a, 1)} for a, n in casts if n in DEFENSIVES],
        "lowest": {"pct": round(100 * low[0]), "at": round(low[1], 1), "covered": any(a <= low[1] <= b for a, b in protected)},
        "pauses": pauses, "deaths": deaths[:5], "dead": len(deaths),
        "top": [{"name": n, "pct": round(100 * v / damage[me])} for n, v in mine.most_common(5)] if damage[me] else [],
        "taken": more_than_most(took, me, len(players) or len(names)),
        "peaks": wow_plan.peaks(raid, length, starts or [(0, 0.0)]),
    }
    died = next((d for d in deaths if d["me"]), None)
    if died:
        out["my_death"] = {"at": died["at"], "covered": any(a <= died["at"] <= b + 1 for a, b in protected),
                           "hits": [{"name": n, "amount": int(v)} for n, v in
                                    group((n, v) for a, n, v in hits if died["at"] - 8 <= a <= died["at"] + 0.5)[:4]]}
    if SPECS.get(out["spec"], ("", "", ""))[2] == "healer":
        out["healing"] = wow_heal.healing(rows, lambda g: owner(g, owners), me, {g for g, s in specs.items() if SPECS.get(s, ("", "", ""))[2] == "healer"},
                                          out["spec"], start, length, deaths, kill)
    out["before"] = {k: before[k] for k in ("dps", "boss_hp", "seconds", "kill")} | \
        {"pct": before["holy_power"]["pct"], "hps": (before.get("healing") or {}).get("hps")} if before else None
    out["tips"] = tips(out)
    return out


def group(pairs) -> list:
    c = collections.Counter()
    for n, v in pairs:
        c[n] += v
    return c.most_common()


def more_than_most(took: dict, me: str, players: int) -> list[dict]:
    """What hit me clearly more than half the raid (tanks' own hits and what barely matters left out)."""
    total = sum(took[me].values()) or 1
    out = []
    for spell, v in took[me].items():
        others = sorted([c[spell] for p, c in took.items() if p != me and c[spell]] + [0] * players)[-(players - 1 or 1):]
        median = others[len(others) // 2]
        if v > 1.4 * median and v - median > 0.04 * total:
            out.append({"name": spell, "amount": int(v), "median": int(median)})
    return sorted(out, key=lambda x: x["median"] - x["amount"])[:3]


def faults(f: dict) -> list[tuple[str, str]]:
    """What to do better, the ones that weigh the most first: [(kind, words)]. The kinds are counted over the nights
    (wow_progress.py), so they stay the same."""
    if f.get("arena"):
        return wow_arena.faults(f, clock)
    out = []
    healer, ret = "healing" in f, f.get("spec", RET) in (0, RET)
    d = f.get("my_death")
    if d:
        what = d["hits"][0]["name"] if d["hits"] else "damage"
        out.append(("died" if d["covered"] else "died-bare", f"You died at {clock(d['at'])} to {what}" + ("." if d["covered"] else ", with no defensive up.")))
    if healer:
        out += wow_heal.faults(f, clock)
    elif not f["potion"]:
        out.append(("potion", "No combat potion: drink it with the first " + ("Avenging Wrath." if ret else "cooldowns.")))
    low = f["lowest"]
    if not d and low["pct"] <= 40 and not low["covered"]:
        out.append(("low", f"Down to {low['pct']}% health at {clock(low['at'])} with no defensive up: keep one for that hit."))
    if ret:
        for c in f["cooldowns"]:
            if c["max"] - c["used"] >= (1 if COOLDOWNS[c["name"]] >= 60 else 2) and f["seconds"] >= 60 and not d:
                out.append(("cooldown", f"{c['name']}: {c['used']} uses, {c['max']} would fit."))
        by = f["holy_power"]["by"]
        if by.get("Wake of Ashes", 0) >= 4:
            out.append(("power", f"Wake of Ashes wasted {by['Wake of Ashes']} Holy Power: press it at 2 or less."))
        if by.get("Judgment", 0) >= 5:
            out.append(("power", "Spend before Divine Toll: it went off with Holy Power full."))
        if (f["holy_power"]["pct"] or 0) >= 30:
            out.append(("power", f"{f['holy_power']['pct']}% of the Holy Power wasted: at 5, spend before you build."))
    long = [p for p in f["pauses"] if p["s"] >= (8 if healer else 4) and not (d and p["at"] + p["s"] >= d["at"])]       # dead is not idle
    if long:
        worst = max(long, key=lambda p: p["s"])
        out.append(("idle", f"Idle for {worst['s']:.0f} s at {clock(worst['at'])}."))
    for t in f["taken"][:1]:
        out.append(("taken", f"{t['name']} hit you more than it hit most of the raid."))
    return out


def tips(f: dict) -> list[str]:
    """At most three things for the next pull."""
    return [words for _, words in faults(f)][:3] or ["Clean match: do it again." if f.get("arena") else "Clean fight: do it again."]


class Reader:
    """Feeds on the log's lines; the fights come out of feed()."""

    def __init__(self, history: list[dict] | None = None, arenas: list[dict] | None = None, name: str = ""):
        self.owners: dict[str, str] = {}
        self.fight: list | None = None
        self.arena: list | None = None
        self.round = 0                                            # of a Solo Shuffle
        self.me = ""                                              # my number, once seen
        self.name = name.lower()                                  # another of the raid to look at instead
        self.plan: wow_plan.Plan | None = None
        self.plans = wow_plan.plans()
        self.history = history if history is not None else []     # the caller's own lists, even empty
        self.arenas = arenas if arenas is not None else []

    def before(self, boss: str, difficulty: str, start: float, spec: int) -> dict | None:
        """The last try at the boss tonight, with the same spec."""
        for f in reversed(self.history):
            if f["boss"] == boss and f["difficulty"] == difficulty and f.get("spec", RET) == spec and 0 < start - f["start"] < 8 * 3600:
                return f
        return None

    def planned(self, r: list[str], start: float) -> wow_plan.Plan:
        """The plan of a fight starting: ours for the boss, plus what hurt in tonight's last tries."""
        seen = [f for f in self.history if f["boss"] == r[2] and f["difficulty"] == DIFFICULTY.get(r[3], r[3])
                and 0 < start - f["start"] < 8 * 3600][-3:]
        return wow_plan.Plan(self.plans.get(r[1]) if r[3] == "15" else None, [p for f in seen for p in f.get("peaks", [])])

    def corrects(self, t: float, r: list[str]) -> bool:
        """Does this line, late as it comes, change what the plan says next?"""
        if self.plan is None or len(r) < 11:
            return False
        at = t - self.fight[0][0]
        if r[0] in ("SPELL_CAST_START", "SPELL_CAST_SUCCESS") and r[1].startswith(NPC):
            return self.plan.cast(at, r[10])
        if r[0] == "SPELL_CAST_SUCCESS" and is_me(r):
            if r[10] in PLANNED:
                return self.plan.use(at, PLANNED[r[10]])
            if POTION.search(r[10]):
                return self.plan.use(at, "potion")
        return False

    def known(self, r: list[str]):
        if len(r) > 2 and r[0] != "COMBATANT_INFO" and (r[1].startswith("Player-") and r[2].split("-")[0].lower() == self.name if self.name else is_me(r)):
            self.me = r[1]

    def matched(self, rows: list, round_: int) -> dict | None:
        """An arena match, or a round of a shuffle, that ended."""
        fighters = {r[1]: fighter(r) for _, r in rows if r[0] == "COMBATANT_INFO"}
        if self.me not in fighters or rows[-1][0] - rows[0][0] < 5:
            return None
        seen = {s["name"] for f in self.arenas if f["spec"] == fighters[self.me][0] for s in f["saves"]}
        f = wow_arena.analyze(rows, lambda g: owner(g, self.owners), self.me, {g: s for g, (s, _) in fighters.items()}, {g: t for g, (_, t) in fighters.items()},
                              pretty, seen, round_)
        if f is None:
            return None
        f["tips"] = tips(f)
        self.arenas.append(f)
        return {"type": "end", "ended": rows[-1][0], "fight": f}

    def in_arena(self, row: tuple) -> dict | None:
        t, r = row
        if r[0] == "ARENA_MATCH_START":
            shuffle = len(r) > 3 and wow_arena.bracket(r[3]) == "solo"
            rows, self.arena = self.arena, [row]
            told = self.matched(rows, self.round) if rows and shuffle and self.round else None
            self.round = self.round + 1 if rows and shuffle else int(shuffle)
            return told or {"type": "arena", "at": t}
        if r[0] == "ZONE_CHANGE" and t - self.arena[0][0] > 5:    # left before the end
            self.arena = None
            return {"type": "reset"}
        self.arena.append(row)
        if r[0] != "ARENA_MATCH_END":
            return None
        rows, self.arena = self.arena, None
        return self.matched(rows, self.round) or {"type": "reset"}

    def feed(self, line: str) -> dict | None:
        row = parse(line)
        if row is None:
            return None
        t, r = row
        owned(r, self.owners)
        if not self.me or self.name or r[0] == "SPELL_CAST_SUCCESS":
            self.known(r)
        if r[0] == "ARENA_MATCH_START" or self.arena is not None:
            return self.in_arena(row)
        if r[0] == "ENCOUNTER_START" and len(r) > 4:
            self.fight, self.plan = [row], self.planned(r, t)
            return {"type": "start", "boss": r[2], "at": t, "plan": self.plan.told()}
        if self.fight is None:
            return None
        self.fight.append(row)
        if r[0] == "COMBATANT_INFO" and r[1] == self.me and SPECS.get(fighter(r)[0], ("", "", ""))[2] == "healer":
            self.plan.healer = True                               # no burst to plan, only what is coming
            return {"type": "plan", "at": self.fight[0][0], "plan": self.plan.told()}
        if r[0] != "ENCOUNTER_END":
            return {"type": "plan", "at": self.fight[0][0], "plan": self.plan.told()} if self.corrects(t, r) else None
        rows, self.fight = self.fight, None
        if t - rows[0][0] < SHORTEST_S:
            return {"type": "reset"}
        first = rows[0][1]
        spec = next((fighter(x)[0] for _, x in rows if x[0] == "COMBATANT_INFO" and x[1] == self.me), 0)
        f = analyze(rows, self.owners, self.before(first[2], DIFFICULTY.get(first[3], first[3]), rows[0][0], spec),
                    self.plan.starts, self.me if self.name else None)
        if f is None:
            return None
        self.history.append(f)
        return {"type": "end", "ended": t, "fight": f}


# ---- kept on disk ----

def load(name: str = "history") -> list[dict]:
    out = []
    try:
        for line in (STATE / f"{name}.jsonl").read_text(encoding="utf-8").splitlines():
            out.append(json.loads(line))
    except (OSError, json.JSONDecodeError):
        pass
    return out


def write(path: Path, text: str):
    STATE.mkdir(parents=True, exist_ok=True)
    tmp = path.with_suffix(".tmp")
    tmp.write_text(text, encoding="utf-8")
    tmp.replace(path)


def newest() -> str | None:
    files = glob.glob(os.path.join(glob.escape(LOGS), "WoWCombatLog*.txt"))
    return max(files, key=os.path.getmtime) if files else None


def say(event: dict):
    print(json.dumps(event, ensure_ascii=False), flush=True)


def watch():
    history, arenas = load(), load("arenas")
    if history:
        say({"type": "last", "fight": history[-1]})
    reader = Reader(history, arenas)
    try:
        place = json.loads((STATE / "place.json").read_text())        # after the last fight told, in which file
    except (OSError, json.JSONDecodeError):
        place = {}
    path, file, rest = None, None, b""
    bar = os.getppid()
    while os.getppid() == bar:                                        # until the bar that asked is gone
        now = newest()
        if now and now != path:
            if file:
                file.close()
            path, file, rest = now, open(now, "rb"), b""  # noqa: SIM115
            reader.fight = reader.arena = None
            if place.get("file") == now and place.get("at", 0) <= os.path.getsize(now):
                file.seek(place["at"])
        chunk = file.read(4 << 20) if file else b""
        if not chunk:
            time.sleep(1)
            continue
        *lines, rest = (rest + chunk).split(b"\n")
        for line in lines:
            event = reader.feed(line.decode("utf-8", "replace"))
            if not event:
                continue
            if event["type"] == "end":
                name, kept = ("arenas", arenas) if event["fight"].get("arena") else ("history", history)
                if event["fight"]["start"] in {f["start"] for f in kept[:-1]}:          # read again after a restart
                    kept.pop()
                    continue
                event["late"] = round(time.time() - event.pop("ended"), 1)       # how long the game held the lines
                if event["late"] > STALE_S:
                    event["type"] = "last"
                del kept[:-KEEP]
                write(STATE / f"{name}.jsonl", "".join(json.dumps(f, ensure_ascii=False) + "\n" for f in kept))
                place = {"file": path, "at": file.tell() - len(rest)}
                write(STATE / "place.json", json.dumps(place))
            say(event)


def main(argv: list[str]) -> int:
    cmd = argv[0] if argv else "last"
    sys.stdout.reconfigure(encoding="utf-8")                          # a pipe on Windows is cp1252
    if cmd == "watch":
        watch()
    elif cmd == "last":
        h = load()
        print(json.dumps({"ok": bool(h), **({"fight": h[-1]} if h else {"error": "no fight yet: /combatlog in the game"})},
                         ensure_ascii=False))
        return 0 if h else 1
    elif cmd == "list":
        print(json.dumps({"ok": True, "fights": load()}, ensure_ascii=False))
    elif cmd == "arena":
        h = load("arenas")
        print(json.dumps({"ok": bool(h), **({"fight": h[-1]} if h else {"error": "no arena yet: /combatlog in the game"})}, ensure_ascii=False))
        return 0 if h else 1
    elif cmd == "progress":
        import wow_progress
        print(json.dumps(wow_progress.told(load(), load("arenas")), ensure_ascii=False))
    elif cmd == "analyze" and len(argv) in (2, 3):
        reader = Reader(name=argv[2] if len(argv) == 3 else "")
        with open(argv[1], encoding="utf-8", errors="replace") as f:
            for line in f:
                event = reader.feed(line)
                if event and event["type"] == "end":
                    say(event["fight"])
    else:
        print(__doc__, file=sys.stderr)
        return 2
    return 0


if __name__ == "__main__":
    try:
        sys.exit(main(sys.argv[1:]))
    except (KeyboardInterrupt, BrokenPipeError):
        sys.exit(0)
