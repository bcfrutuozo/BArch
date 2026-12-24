#!/usr/bin/env python3
"""One fight in full, for the Armory's deep dive: who did what in each second of it, every cast, buff and debuff, the enemies'
casts and health, the resources, and what to do better.

    wow_deep.py ID       a fight of the Live tab's list, as JSON

Read again from the combat log each time (the text, or the packed one of wow_archive.py), so nothing else is kept. The damage is
counted by wow_live.Meter itself: the numbers are the same. deep() is pure; tests in agent/tests/test_wow_deep.py.
"""
from __future__ import annotations

import collections
import json
import os
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))       # python3 -I leaves it out
import wow  # noqa: E402
import wow_cores  # noqa: E402
import wow_live  # noqa: E402

BEFORE_S = 180                                   # read before the fight too: whose the pets are is told as they are called
AFTER_S = 15
MORE = {"SPELL_AURA_APPLIED", "SPELL_AURA_REMOVED", "SPELL_CAST_START", "SPELL_ENERGIZE"}
GLOBAL_S = 1.5                                   # what a cast keeps a player busy, at most
POWERS = {"0": "Mana", "1": "Rage", "2": "Focus", "3": "Energy", "4": "Combo points", "6": "Runic power", "7": "Soul shards", "8": "Astral power", "9": "Holy power",
          "11": "Maelstrom", "12": "Chi", "13": "Insanity", "16": "Arcane charges", "17": "Fury", "18": "Pain", "19": "Essence"}
MOST = {"spells": 40, "others": 15, "buffs": 45, "debuffs": 20, "casts": 30, "enemy": 24}


class Unit(wow_live.Unit):
    def __init__(self, name: str = ""):
        super().__init__(name)
        self.each = {k: {} for k in wow_live.KINDS}           # {(spell, pet): {second: [total, hits, crits, too much]}}
        self.onto = {k: {} for k in wow_live.KINDS}           # {who: {second: total}}

    def add(self, kind, at, spell, other, amount, crit=False, over=0.0):
        super().add(kind, at, spell, other, amount, crit, over)
        s = self.each[kind].setdefault(spell, {}).setdefault(at, [0.0, 0, 0, 0.0])
        s[0] += amount
        s[1] += 1
        s[2] += crit
        s[3] += over
        o = self.onto[kind].setdefault(other, {})
        o[at] = o.get(at, 0.0) + amount

    def adopt(self, pet: Unit):
        super().adopt(pet)
        for k in wow_live.KINDS:
            for (spell, _), seconds in pet.each[k].items():
                mine = self.each[k].setdefault((spell, pet.name), {})
                for at, s in seconds.items():
                    mine[at] = [a + b for a, b in zip(mine.get(at, [0.0, 0, 0, 0.0]), s)]
            for who, seconds in pet.onto[k].items():
                o = self.onto[k].setdefault(who, {})
                for at, v in seconds.items():
                    o[at] = o.get(at, 0.0) + v


class Fight(wow_live.Fight):
    kept_as = Unit


class Meter(wow_live.Meter):
    fights_as = Fight

    def __init__(self, wanted: int, specs: dict[str, int] | None = None):
        super().__init__(specs)
        self.wanted, self.found = wanted, None

    def finish(self):
        f = self.fight
        if f and int(f.start) == self.wanted:
            self.found = f
        return super().finish()


class Spans:
    """What is on, by name: from the first of them to the last one off."""

    def __init__(self):
        self.on: dict[str, dict] = {}
        self.spans = collections.defaultdict(list)

    def start(self, name: str, by, at: float):
        self.on.setdefault(name, {}).setdefault(by, at)

    def stop(self, name: str, by, at: float):
        held = self.on.get(name)
        if not held:
            if not self.spans[name]:                          # on since before the pull
                self.spans[name].append((0.0, at))
        elif by in held:
            first = min(held.values())
            del held[by]
            if held:
                held[next(iter(held))] = first                # still on from another one
            else:
                self.spans[name].append((first, at))

    def told(self, end: float, most: int) -> list[dict]:
        for name, held in self.on.items():
            if held:
                self.spans[name].append((min(held.values()), end))
        out = []
        for name, spans in self.spans.items():
            joined: list[list[float]] = []
            for a, b in sorted(spans):
                if joined and a <= joined[-1][1] + 0.05:
                    joined[-1][1] = max(joined[-1][1], b)
                else:
                    joined.append([a, b])
            out.append({"name": name, "up": round(sum(b - a for a, b in joined), 1), "spans": [round(x, 1) for s in joined for x in s]})
        return sorted(out, key=lambda x: -x["up"])[:most]


def active(casts: list[float], length: float) -> float:
    """The share of the fight spent pressing something: each cast counts until the next, at most a global cooldown."""
    marks = [*casts, length]
    return min(1.0, sum(min(GLOBAL_S, b - a) for a, b in zip(marks, marks[1:])) / max(1.0, length))


def flat(seconds: dict, width: int) -> list[int]:
    """{second: numbers} as one row of numbers: second, then its `width` ones, and again."""
    return [n for at in sorted(seconds) for n in (at, *(round(x) for x in (seconds[at][:width] if width > 1 else [seconds[at]])))]


def deep(rows: list, wanted: int, specs: dict[str, int] | None = None) -> dict | None:
    """rows: [(seconds, fields, line)] around the fight; wanted: its number, the second it started."""
    m = Meter(wanted, specs)
    for _, _, line in rows:
        m.feed(line)
    m.finish()
    f = m.found
    if f is None:
        return None
    start, end = f.start, f.end if f.kind != "other" else f.hit
    length = max(1.0, end - start)
    f.live = False
    out = f.told(m.me, m.specs)
    ids = {p["id"] for p in out["players"]}
    inside = [(t, r) for t, r, _ in rows if start <= t <= end]

    casts, buffs, debuffs = collections.defaultdict(list), collections.defaultdict(Spans), collections.defaultdict(Spans)
    power = collections.defaultdict(lambda: collections.defaultdict(lambda: collections.defaultdict(lambda: [0.0, 0.0])))
    enemy: dict[str, dict[str, list[float]]] = {}
    health: dict[str, dict] = {}
    for t, r in inside:
        kind, at = r[0], round(t - start, 1)
        if len(r) < 11:
            continue
        ours = bool(wow_live.bits(r[3]) & wow_live.GROUP)
        if kind == "SPELL_CAST_SUCCESS" and r[1] in ids:
            casts[r[1]].append((at, r[10]))
        elif kind in ("SPELL_CAST_START", "SPELL_CAST_SUCCESS") and not ours and r[1].startswith(wow.NPC):
            enemy.setdefault(r[10], {"by": r[2], "SPELL_CAST_START": [], "SPELL_CAST_SUCCESS": []})[kind].append(at)
        elif kind in ("SPELL_AURA_APPLIED", "SPELL_AURA_REMOVED") and len(r) > 12:
            who, on = wow.owner(r[1], m.owners), kind.endswith("APPLIED")
            if r[5] in ids:                                       # good and bad ones on a player
                s = buffs[r[5], r[12] == "BUFF"]
            elif r[12] == "DEBUFF" and who in ids and r[5].startswith(wow.NPC):
                s = debuffs[who]
            else:
                continue
            (s.start if on else s.stop)(r[10], (r[1], r[5]), at)
        elif kind == "SPELL_ENERGIZE" and r[5] in ids and len(r) > 15:
            p = power[r[5]][r[-2]][r[10]]
            p[0] += wow.num(r[-4])
            p[1] += wow.num(r[-3])
        elif kind in wow_live.HURT and kind != "SWING_DAMAGE" and len(r) > 15 and r[12] == r[5] and r[5].startswith(wow.NPC) and wow.num(r[15]) > 0 \
                and not wow_live.bits(r[7]) & wow_live.GROUP:
            h = health.setdefault(r[5], {"name": r[6], "most": 0.0, "at": {}})
            h["most"] = max(h["most"], wow.num(r[15]))
            h["at"][int(at)] = round(100 * wow.num(r[14]) / wow.num(r[15]), 1)
    big = max((h["most"] for h in health.values()), default=0)
    for p in out["players"]:
        u = f.units[p["id"]]
        for k in wow_live.KINDS:
            p[k] = {"total": p[k]["total"], "over": p[k]["over"],
                    "spells": [{"name": s["name"], "pet": s["pet"], "most": s["most"], "v": flat(u.each[k][s["name"], s["pet"]], 4 if k == "healing" else 3)}
                               for s in p[k]["spells"][:MOST["spells"]]],
                    "others": [{"name": n, "v": flat(u.onto[k][n], 1)} for n, _ in p[k]["others"][:MOST["others"]]]}
        mine = casts[p["id"]]
        by = collections.defaultdict(list)
        for at, name in mine:
            by[name].append(at)
        p["casts"] = [{"name": n, "at": v} for n, v in sorted(by.items(), key=lambda x: -len(x[1]))[:MOST["casts"]]]
        p["cast"] = len(mine)
        p["active"] = round(100 * active([at for at, _ in mine], length))
        p["buffs"] = buffs[p["id"], True].told(length, MOST["buffs"])
        p["harms"] = buffs[p["id"], False].told(length, MOST["debuffs"])
        p["debuffs"] = debuffs[p["id"]].told(length, MOST["debuffs"])
        p["power"] = [{"name": POWERS.get(k, "Resource"), "gained": round(sum(v[0] for v in by.values())), "wasted": round(sum(v[1] for v in by.values())),
                       "by": [[n, round(v[0]), round(v[1])] for n, v in sorted(by.items(), key=lambda x: -x[1][1])[:8]]} for k, by in power[p["id"]].items()]
    out["enemies"] = [{"name": h["name"], "v": [x for at in sorted(h["at"]) for x in (at, h["at"][at])]} for h in health.values() if h["most"] >= 0.25 * big][:6]
    told = [{"name": n, "by": e["by"], "at": e["SPELL_CAST_START"] or e["SPELL_CAST_SUCCESS"]} for n, e in enemy.items()]
    out["enemy_casts"] = sorted(sorted(told, key=lambda e: len(e["at"]))[:MOST["enemy"]], key=lambda e: e["at"][0])
    out["advice"] = advice(inside, m, f)
    return out


def advice(inside: list, m: Meter, f: Fight) -> dict | None:
    """What the panel of agent/wow.py says of a boss fight, all of it."""
    if f.kind != "boss" or not m.me or inside[0][1][0] != "ENCOUNTER_START":
        return None
    a = wow.analyze(inside, m.owners)
    if a is None:
        return None
    return {**{k: a.get(k) for k in ("holy_power", "cooldowns", "potion", "defensives", "lowest", "pauses", "taken")}, "faults": [words for _, words in wow.faults(a)]}


# ---- the log around a fight ----

def moment(line: bytes) -> float | None:
    row = wow.parse(line.decode("utf-8", "replace"))
    return row[0] if row else None


def seek(file, size: int, at: float) -> int:
    """Where the first line of `at` or later is, to a few lines: the log is in order."""
    low, high = 0, size
    while high - low > 1 << 16:
        middle = (low + high) // 2
        file.seek(middle)
        file.readline()
        t = None
        for _ in range(5):
            t = t or moment(file.readline())
        if t is not None and t < at:
            low = middle
        else:
            high = middle
    return low


def lines_of(path: Path, start: float, end: float):
    """The lines between two moments, of a text or a packed log."""
    if path.suffix == ".zst":
        from compression import zstd
        file = zstd.open(path, "rb")
    else:
        file = open(path, "rb")  # noqa: SIM115
        file.seek(seek(file, path.stat().st_size, start))
        if file.tell():
            file.readline()
    with file:
        late = 0
        for i, line in enumerate(file):
            if path.suffix == ".zst" and not late and i % 200:        # a packed one is read from its beginning: looked at now and then
                held.append(line)
            else:
                held = [line]
                t = moment(line)
                late = late or (t is not None and t >= start)
            if late:
                yield from held
                held = []
                if i % 200 == 0 and (t := moment(line)) and t > end:
                    return


def log_of(at: float) -> Path | None:
    """The log a moment is in: the one that began last before it."""
    logs = Path(wow.LOGS)
    best = None
    for path in [*logs.glob("WoWCombatLog*.txt"), *(logs / "Archive").glob("WoWCombatLog*.txt.zst")]:
        if path.stat().st_mtime < at - 5:
            continue
        first = next((t for t in map(moment, first_lines(path)) if t), None)
        if first is not None and first <= at + 1 and (best is None or first > best[0]):
            best = first, path
    return best[1] if best else None


def first_lines(path: Path) -> list[bytes]:
    if path.suffix == ".zst":
        from compression import zstd
        with zstd.open(path, "rb") as f:
            return [f.readline() for _ in range(3)]
    with open(path, "rb") as f:
        return [f.readline() for _ in range(3)]


def main(argv: list[str]) -> int:
    sys.stdout.reconfigure(encoding="utf-8")
    if len(argv) != 1 or not argv[0].isdigit():
        print(__doc__, file=sys.stderr)
        return 2
    wow_cores.step_aside()
    wanted = int(argv[0])
    kept = wow_live.get(wow_live.KEPT / f"{wanted}.json", None)
    path = log_of(wanted) if kept else None
    out = None
    if path:
        rows = []
        for raw in lines_of(path, wanted - BEFORE_S, wanted + kept["seconds"] + AFTER_S):
            line = raw.decode("utf-8", "replace")
            at = line.find("  ")
            kind = line[at + 2:line.find(",", at)]
            if kind in wow_live.WANTED or kind in MORE:
                row = wow.parse(line)
                if row and row[0] <= wanted + kept["seconds"] + AFTER_S:
                    rows.append((*row, line))
        out = deep(rows, wanted, wow_live.get(wow_live.KEPT / "specs.json", {}))
    if out is None:
        print(json.dumps({"ok": False, "error": "the combat log of this fight is no longer there" if kept else "that fight is no longer kept"}))
        return 1
    print(json.dumps({"ok": True, "log": os.path.basename(path), "fight": out}, ensure_ascii=False, separators=(",", ":")))
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
