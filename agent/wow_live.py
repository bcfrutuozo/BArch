#!/usr/bin/env python3
"""The Armory's Live tab: a damage meter over the combat log, as soon as the game writes it: in blocks, some
in the middle of a long fight and one when the combat ends. What Details and its like count inside the game, on the core that
draws it, counted here in a process of its own, on the cores the game has the least use for.

    wow_live.py watch         follows the log: one JSON line for the fight of now every second, and the list of the kept ones
    wow_live.py show ID       a fight kept, as JSON
    wow_live.py read FILE     every fight of a log, one line each (nothing is kept)
    wow_live.py import        keeps the fights of every log still in the game's folder, as if the Armory had been open

A fight is a boss, an arena match, or whatever else the group hit until nobody did for a while. Meter is pure; tests in
agent/tests/test_wow_live.py. Only the text file of /combatlog is read, never the game.
"""
from __future__ import annotations

import collections
import glob
import json
import os
import sys
import time
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))       # python3 -I leaves it out
import wow  # noqa: E402
import wow_cores  # noqa: E402
from wow_specs import SPECS, pretty  # noqa: E402

KEPT = wow.STATE / "live"
KEEP = {"boss": 80, "arena": 30, "other": 12}      # fights kept of each kind
SHORTEST = {"boss": 10, "arena": 5, "other": 15}   # seconds
QUIET_S = 8                                        # nobody hits anything: the pull is over
SILENT_S = 12                                      # nothing written: maybe over, maybe the game is holding the rest of it (over a minute was seen)
LOOK_S = 0.1                                       # between two looks at the end of the file: some microseconds each. Not a watch on the
                                                   # folder: Windows tells of a growing file late, while the game keeps it open
POINTS = 120                                       # of a line over time: a longer fight has wider steps
RECAP_S, RECAP = 12, 12                            # what a death tells: its last seconds, at most so many events
GROUP, FRIEND = 0x7, 0x10                          # flags of a unit: me, my party or my raid; friendly
STAGGER = "115069"                                 # a brewmaster's own damage put off, not healing

HURT = {"SPELL_DAMAGE": 31, "SPELL_PERIODIC_DAMAGE": 31, "RANGE_DAMAGE": 31, "DAMAGE_SHIELD": 31, "SWING_DAMAGE": 28}
HEALS = {"SPELL_HEAL", "SPELL_PERIODIC_HEAL"}
WANTED = {*HURT, *HEALS, "SWING_DAMAGE_LANDED", "ENVIRONMENTAL_DAMAGE", "SPELL_ABSORBED", "SPELL_CAST_SUCCESS", "SPELL_SUMMON", "SPELL_INTERRUPT",
          "SPELL_DISPEL", "SPELL_STOLEN", "SPELL_RESURRECT", "UNIT_DIED", "COMBATANT_INFO", "ENCOUNTER_START", "ENCOUNTER_END", "ARENA_MATCH_START",
          "ARENA_MATCH_END"}
KINDS = ("damage", "healing", "taken")


def wanted(line: str) -> bool:
    """Whether a line is counted at all: more than half are auras and resources."""
    at = line.find("  ")
    return at > 0 and line[at + 2:line.find(",", at)] in WANTED


def bits(flag: str) -> int:
    try:
        return int(flag, 16)
    except ValueError:
        return 0


def short(name: str) -> str:
    return name.split("-")[0]


class Unit:
    """A player with everything its pets and totems did."""

    def __init__(self, name: str = ""):
        self.name = name
        # by kind: {(spell, pet): [total, hits, crits, the biggest, too much]}, {who: total}, {second: total}
        self.spells = {k: {} for k in KINDS}
        self.others = {k: collections.Counter() for k in KINDS}
        self.seconds = {k: collections.Counter() for k in KINDS}
        self.casts = collections.Counter()
        self.stopped, self.dispelled = collections.Counter(), collections.Counter()

    def add(self, kind: str, at: int, spell: tuple[str, str], other: str, amount: float, crit: bool = False, over: float = 0.0):
        s = self.spells[kind].setdefault(spell, [0.0, 0, 0, 0.0, 0.0])
        s[0] += amount
        s[1] += 1
        s[2] += crit
        s[3] = max(s[3], amount)
        s[4] += over
        self.others[kind][other] += amount
        self.seconds[kind][at] += amount

    def adopt(self, pet: Unit):
        """What a pet did before the log told whose it is."""
        for k in KINDS:
            for (spell, _), s in pet.spells[k].items():
                mine = self.spells[k].setdefault((spell, pet.name), [0.0, 0, 0, 0.0, 0.0])
                mine[:] = [mine[0] + s[0], mine[1] + s[1], mine[2] + s[2], max(mine[3], s[3]), mine[4] + s[4]]
            self.others[k] += pet.others[k]
            self.seconds[k] += pet.seconds[k]
        self.stopped += pet.stopped
        self.dispelled += pet.dispelled


def step_of(length: float) -> int:
    step = 2
    while length / step > POINTS:
        step *= 2
    return step


class Fight:
    kept_as = Unit                                          # wow_deep.py keeps more of each

    def __init__(self, kind: str, start: float, name: str = "", difficulty: str = ""):
        self.kind, self.start, self.end, self.name, self.difficulty = kind, start, start, name, difficulty
        self.live, self.kill = True, None
        self.units: dict[str, Unit] = {}
        self.players: set[str] = set()
        self.hit = start                                       # the last time the group hit an enemy
        self.enemies = collections.Counter()
        self.health: dict[str, tuple[float, float]] = {}      # of the enemies: now, most
        self.last = collections.defaultdict(lambda: collections.deque(maxlen=RECAP))
        self.deaths: list[dict] = []
        self.dead: set[str] = set()

    def unit(self, guid: str, name: str) -> Unit:
        u = self.units.get(guid)
        if u is None:
            u = self.units[guid] = self.kept_as(short(name))
        elif not u.name and name:
            u.name = short(name)
        return u

    def left(self) -> int | None:
        """The boss's health in %: of the big ones together, when it is more than one."""
        most = max((m for _, m in self.health.values()), default=0)
        big = [(h, m) for h, m in self.health.values() if m >= 0.5 * most]
        return round(100 * sum(h for h, _ in big) / sum(m for _, m in big)) if most else None

    def told(self, me: str, specs: dict[str, int]) -> dict:
        length = max(1.0, self.end - self.start)
        step = step_of(length)
        count = int(length // step) + 1
        players = []
        for guid, u in self.units.items():
            if not guid.startswith("Player-") or self.players and guid not in self.players:
                continue
            cls, spec = pretty(specs.get(guid, 0))
            one = {"id": guid, "name": u.name, "class": cls, "spec": spec, "role": SPECS.get(specs.get(guid, 0), ("", "", ""))[2], "me": guid == me,
                   "dead": guid in self.dead, "interrupts": u.stopped.most_common(), "dispels": u.dispelled.most_common()}
            for k in KINDS:
                line = [0.0] * count
                for at, v in u.seconds[k].items():
                    line[min(count - 1, at // step)] += v
                spells = sorted(u.spells[k].items(), key=lambda x: -x[1][0])
                one[k] = {"total": round(sum(s[0] for _, s in spells)), "over": round(sum(s[4] for _, s in spells)),
                          "spells": [{"name": n, "pet": pet, "total": round(s[0]), "hits": s[1], "crits": s[2], "most": round(s[3]), "over": round(s[4]),
                                      "casts": u.casts[n] if k != "taken" and not pet else 0} for (n, pet), s in spells[:40]],
                          "others": [[n, round(v)] for n, v in self.merged(u.others[k])[:15]],
                          "line": [round(v / step) for v in line]}
            players.append(one)
        name = self.name or (self.enemies.most_common(1) or [("Fight", 0)])[0][0] + (f" and {len(self.enemies) - 1} more" if len(self.enemies) > 1 else "")
        return {"id": int(self.start), "kind": self.kind, "name": name, "difficulty": self.difficulty, "start": int(self.start), "seconds": round(length, 1),
                "live": self.live, "kill": self.kill, "left": 0 if self.kill else self.left() if self.kind == "boss" else None, "step": step,
                "players": sorted(players, key=lambda p: -p["damage"]["total"]), "deaths": [{**d, "me": d["id"] == me} for d in self.deaths]}

    @staticmethod
    def merged(who: collections.Counter) -> list:
        return [(n, v) for n, v in who.most_common() if v > 0]


class Meter:
    """The log's lines into fights. feed() gives back a fight that ended, when it is worth keeping."""
    fights_as = Fight

    def __init__(self, specs: dict[str, int] | None = None):
        self.owners: dict[str, str] = {}
        self.specs: dict[str, int] = dict(specs or {})          # told at a boss or an arena: until then, what each one was last
        self.me = ""
        self.fight: Fight | None = None
        self.now = 0.0

    def told(self) -> dict | None:
        return self.fight.told(self.me, self.specs) if self.fight else None

    def finish(self) -> dict | None:
        out, self.fight = self.so_far(), None
        return out

    def so_far(self) -> dict | None:
        """The fight as if it had ended at its last line; what comes later still counts, under the same number."""
        f = self.fight
        if f is None:
            return None
        end, f.live = f.end, False
        if f.kind == "other":
            f.end = f.hit
        out = f.told(self.me, self.specs) if f.end - f.start >= SHORTEST[f.kind] else None
        f.end, f.live = end, True
        return out if out and out["players"] else None

    def belongs(self, unit: str, player: str):
        if self.owners.get(unit) == player:
            return
        self.owners[unit] = player
        units = self.fight.units if self.fight else {}
        if unit in units:
            units.setdefault(wow.owner(unit, self.owners), self.fight.kept_as()).adopt(units.pop(unit))

    def learn(self, r: list[str]):
        if r[0] == "SPELL_SUMMON" and len(r) > 5:
            return self.belongs(r[5], r[1])
        i = 9 if r[0].startswith("SWING_") else 12               # whose details the line has, then its owner
        if len(r) > i + 1 and r[i + 1].startswith("Player-") and r[i][:4] in ("Pet-", "Crea", "Vehi"):
            self.belongs(r[i], r[i + 1])

    def source(self, r: list[str]) -> tuple[Unit, str]:
        """(the player behind it, the pet's name when it was one)."""
        guid = wow.owner(r[1], self.owners)
        return (self.fight.unit(guid, r[2]), "") if guid == r[1] else (self.fight.unit(guid, ""), short(r[2]))

    def feed(self, line: str) -> dict | None:
        row = wow.parse(line) if wanted(line) else None
        if row is None:
            return None
        t, r = row
        kind, done = r[0], None
        self.now = t
        if self.fight and self.fight.kind == "other" and t - self.fight.hit > QUIET_S:
            done = self.finish()
        if kind == "ENCOUNTER_START" and len(r) > 4:
            done = self.finish() or done
            self.fight = self.fights_as("boss", t, r[2], wow.DIFFICULTY.get(r[3], ""))
        elif kind == "ARENA_MATCH_START":
            done = self.finish() or done
            self.fight = self.fights_as("arena", t, "Arena " + (r[3] if len(r) > 3 else ""))
        elif kind == "ENCOUNTER_END" and self.fight and self.fight.kind == "boss" or kind == "ARENA_MATCH_END" and self.fight and self.fight.kind == "arena":
            self.fight.end = t
            if kind == "ENCOUNTER_END":
                self.fight.kill = len(r) > 5 and r[5] == "1"
            return self.finish()
        elif kind == "COMBATANT_INFO" and len(r) > 2:
            self.specs[r[1]] = wow.fighter(r)[0]
            if self.fight and self.fight.kind == "boss":
                self.fight.players.add(r[1])
        elif len(r) > 9:
            self.count(t, r)
        return done

    def count(self, t: float, r: list[str]):
        kind, src, dst = r[0], bits(r[3]), bits(r[7])
        if not self.me and wow.is_me(r):
            self.me = r[1]
        self.learn(r)
        ours, theirs = bool(src & GROUP), bool(dst & GROUP)
        # another one's fight beside mine is not mine; a pull begins with a hit on an enemy
        if self.fight is None:
            if kind not in HURT or not ours or theirs or dst & FRIEND:
                return
            self.fight = self.fights_as("other", t)
        f = self.fight
        f.end, at = t, int(t - f.start)
        if ours and r[1].startswith("Player-"):
            f.unit(r[1], r[2])
        if theirs and r[5].startswith("Player-"):
            f.unit(r[5], r[6])
        if kind in HURT and len(r) > HURT[kind] + 7:
            i = HURT[kind]
            spell, amount, put_off = "Melee" if i == 28 else r[10], wow.num(r[i]), wow.num(r[i + 6])
            if i == 31 and not theirs and r[12] == r[5] and r[5].startswith(wow.NPC) and wow.num(r[15]) > 0:
                f.health[r[5]] = wow.num(r[14]), wow.num(r[15])
            if ours and not theirs:
                who, pet = self.source(r)
                who.add("damage", at, (spell, pet), short(r[6]) if r[5].startswith("Player-") else r[6], amount, r[i + 7] == "1")
                f.enemies[r[6]] += amount
                f.hit = t
            elif theirs and not ours and r[5].startswith("Player-"):
                f.unit(r[5], r[6]).add("taken", at, (spell, ""), r[2] if r[2] != "nil" else spell, amount + put_off, r[i + 7] == "1")
                if i == 31:
                    f.last[r[5]].append(self.moment(t, r, spell, r[2], -amount, put_off))
        elif kind == "SWING_DAMAGE_LANDED" and theirs and not ours and len(r) > 34:      # the same hit again, with the health of who took it
            f.last[r[5]].append(self.moment(t, r, "Melee", r[2], -wow.num(r[28]), wow.num(r[34]), 11))
        elif kind == "ENVIRONMENTAL_DAMAGE" and theirs and len(r) > 29:
            f.unit(r[5], r[6]).add("taken", at, (r[28], ""), "The world", wow.num(r[29]))
            f.last[r[5]].append(self.moment(t, r, r[28], "", -wow.num(r[29]), 0, 11))
        elif kind in HEALS and ours and len(r) > 35:
            who, pet = self.source(r)
            good = max(0.0, wow.num(r[31]) - wow.num(r[33]))
            who.add("healing", at, (r[10], pet), short(r[6]), good, r[35] == "1", wow.num(r[33]))
            if theirs and good > 0:
                f.last[r[5]].append(self.moment(t, r, r[10], r[2], good, 0))
        elif kind == "SPELL_ABSORBED" and theirs and r[-10].startswith("Player-") and r[-6] != STAGGER:
            f.unit(r[-10], r[-9]).add("healing", at, (r[-5], ""), short(r[6]), wow.num(r[-3]))
        elif kind == "SPELL_CAST_SUCCESS" and ours and r[1].startswith("Player-"):
            f.unit(r[1], r[2]).casts[r[10]] += 1
        elif kind in ("SPELL_INTERRUPT", "SPELL_DISPEL", "SPELL_STOLEN") and ours and len(r) > 13:
            who, _ = self.source(r)
            (who.stopped if kind == "SPELL_INTERRUPT" else who.dispelled)[r[13]] += 1
        elif kind == "SPELL_RESURRECT":
            f.dead.discard(r[5])
        elif kind == "UNIT_DIED" and theirs and r[5].startswith("Player-") and r[-1] != "1":      # 1: feigned
            self.died(t, r)

    @staticmethod
    def moment(t: float, r: list[str], spell: str, by: str, amount: float, put_off: float, i: int = 14) -> tuple:
        """Something that moved a player's health, and what was left of it."""
        most = wow.num(r[i + 1])
        return t, spell, "" if by == "nil" else short(by), round(amount), round(put_off), round(100 * wow.num(r[i]) / most) if most else None

    def died(self, t: float, r: list[str]):
        f = self.fight
        recap = [m for m in f.last[r[5]] if t - m[0] <= RECAP_S]
        hits = [m for m in recap if m[3] < 0]
        cls, _ = pretty(self.specs.get(r[5], 0))
        f.dead.add(r[5])
        f.last[r[5]].clear()
        f.deaths.append({"id": r[5], "name": short(r[6]), "class": cls, "at": round(t - f.start, 1), "to": hits[-1][1] if hits else "",
                         "by": hits[-1][2] if hits else "",
                         "recap": [{"before": round(t - m[0], 1), "name": m[1], "by": m[2], "amount": m[3], "absorbed": m[4], "health": m[5]} for m in recap]})


# ---- kept on disk ----

def brief(f: dict) -> dict:
    mine = next((p for p in f["players"] if p["me"]), None)
    return {**{k: f[k] for k in ("id", "kind", "name", "difficulty", "start", "seconds", "kill", "left")}, "dead": len(f["deaths"]),
            "dps": round(mine["damage"]["total"] / max(1, f["seconds"])) if mine else 0,
            "hps": round(mine["healing"]["total"] / max(1, f["seconds"])) if mine else 0}


def too_many(fights: list[dict]) -> set[int]:
    """The oldest of each kind over its share. Pure."""
    out = set()
    for kind, most in KEEP.items():
        out |= {f["id"] for f in sorted((f for f in fights if f["kind"] == kind), key=lambda f: -f["id"])[most:]}
    return out


def put(path: Path, what):
    path.parent.mkdir(parents=True, exist_ok=True)
    tmp = path.with_suffix(".tmp")
    tmp.write_text(json.dumps(what, ensure_ascii=False), encoding="utf-8")
    tmp.replace(path)


def get(path: Path, other):
    try:
        return json.loads(path.read_text(encoding="utf-8"))
    except (OSError, ValueError):
        return other


def keep(f: dict, fights: list[dict]) -> list[dict]:
    put(KEPT / f"{f['id']}.json", f)
    fights = [x for x in fights if x["id"] != f["id"]] + [brief(f)]
    old = too_many(fights)
    for i in old:
        (KEPT / f"{i}.json").unlink(missing_ok=True)
    fights = sorted((x for x in fights if x["id"] not in old), key=lambda x: x["id"])
    put(KEPT / "list.json", fights)
    return fights


def following(files: list[str], current: str | None) -> str | None:
    """The log after this one (files: the oldest first); without one, the newest. Pure."""
    if current not in files:
        return files[-1] if files else None
    i = files.index(current)
    return files[i + 1] if i + 1 < len(files) else None


def logs() -> list[str]:
    return sorted(glob.glob(os.path.join(glob.escape(wow.LOGS), "WoWCombatLog*.txt")), key=os.path.getmtime)


def watch():
    wow_cores.step_aside()
    fights = get(KEPT / "list.json", [])
    place = get(KEPT / "place.json", {})                    # after the last fight kept, in which file
    meter = Meter(get(KEPT / "specs.json", {}))
    path, file, rest, told, looked, moved, size, held, fresh = None, None, b"", 0.0, 0.0, time.time(), 0, False, False
    parent = os.getppid()
    wow.say({"type": "list", "fights": fights})
    while os.getppid() == parent:                           # on Windows it never changes: there a closed pipe ends this
        chunk = file.read(1 << 20) if file else b""
        now = time.time()
        if not chunk and now - looked > 3:
            looked = now
            files = logs()
            after = place.get("file") if path is None and place.get("file") in files else following(files, path)
            if after:
                ended = meter.finish()
                if ended:
                    fights = keep(ended, fights)
                if file:
                    file.close()
                path, file, rest = after, open(after, "rb"), b""  # noqa: SIM115
                if place.get("file") == path and place.get("at", 0) <= os.path.getsize(path):
                    file.seek(place["at"])
                continue
        if chunk:
            moved, held, fresh = now, False, True
            size = os.path.getsize(path)
            *lines, rest = (rest + chunk).split(b"\n")
            ended = None
            for line in lines:
                f = meter.feed(line.decode("utf-8", "replace"))
                if f:
                    ended = f
                    fights = keep(f, fights)
        else:
            ended = None
            if meter.fight and not held and now - moved > SILENT_S:
                held, ended = True, meter.so_far()
                if ended:
                    fights = keep(ended, fights)
        if ended:
            # what is still in hand is after it, or is read again: a fight has one number, its start
            if meter.fight is None:
                place = {"file": path, "at": file.tell() - len(rest)}
                put(KEPT / "specs.json", dict(list(meter.specs.items())[-500:]))
                put(KEPT / "place.json", place)
            wow.say({"type": "list", "fights": fights})
        reading = bool(file) and size - file.tell() > 4 << 20        # what was written with the Armory closed
        if ended or fresh and now - told >= 1 or now - told >= 5:
            told, fresh = now, False
            wow.say({"type": "state", "reading": round(100 * file.tell() / size) if reading else None, "at": meter.now or None, "log": bool(file),
                     "written": os.path.getmtime(path) if file else None})
            if not reading and meter.fight and not held and meter.fight.end - meter.fight.start >= 2:
                wow.say({"type": "fight", "fight": meter.told()})
            elif ended and not reading:
                wow.say({"type": "fight", "fight": ended})
        if len(chunk) < 1 << 20:
            time.sleep(LOOK_S)


def main(argv: list[str]) -> int:
    sys.stdout.reconfigure(encoding="utf-8")                          # a pipe on Windows is cp1252
    if argv == ["watch"]:
        watch()
    elif len(argv) == 2 and argv[0] == "show" and argv[1].isdigit():
        f = get(KEPT / f"{argv[1]}.json", None)
        print(json.dumps({"ok": True, "fight": f} if f else {"ok": False, "error": "that fight is no longer kept"}, ensure_ascii=False))
        return 0 if f else 1
    elif argv == ["import"]:
        fights = get(KEPT / "list.json", [])
        known = {f["id"] for f in fights}
        for log in logs()[:-1]:                                       # the newest is the watch's
            meter = Meter()
            with open(log, encoding="utf-8", errors="replace") as file:
                for f in [*(meter.feed(line) for line in file), meter.finish()]:
                    if f and f["id"] not in known:
                        fights = keep(f, fights)
            put(KEPT / "specs.json", {**meter.specs, **get(KEPT / "specs.json", {})})
        print(json.dumps({"ok": True, "added": len({f["id"] for f in fights} - known)}))
    elif len(argv) == 2 and argv[0] == "read":
        meter = Meter()
        with open(argv[1], encoding="utf-8", errors="replace") as file:
            for line in file:
                f = meter.feed(line)
                if f:
                    wow.say(f)
        f = meter.finish()
        if f:
            wow.say(f)
    else:
        print(__doc__, file=sys.stderr)
        return 2
    return 0


if __name__ == "__main__":
    try:
        sys.exit(main(sys.argv[1:]))
    except (KeyboardInterrupt, BrokenPipeError):
        sys.exit(0)
    except OSError as e:                                              # a closed pipe on Windows is EINVAL
        sys.exit(0 if e.errno in (22, 32) and not e.filename else 1)
