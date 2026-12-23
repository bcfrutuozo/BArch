"""A healer's boss fight, from the combat log's lines (agent/wow.py): what the healing was, how much of it was too much, the
mana, the cooldowns, and who died while one was ready. Compared with the other healers of the same raid, whose job was the
same. Pure; tests in agent/tests/test_wow_heal.py."""
from __future__ import annotations

import collections

HEALS = {"SPELL_HEAL", "SPELL_PERIODIC_HEAL"}
AMOUNT, OVER = 31, 33                           # the fields of a heal's line
MANA = "0"
WAVE_S = 15                                     # deaths this close to the end of a wipe are the wipe
# the ones worth planning, by spec, with their seconds on the guides; two uses closer than that shorten it (talents)
COOLDOWNS = {
    65: {"Aura Mastery": 180, "Avenging Wrath": 120, "Divine Toll": 60, "Blessing of Sacrifice": 120, "Lay on Hands": 600},
    105: {"Tranquility": 180, "Incarnation: Tree of Life": 180, "Convoke the Spirits": 120, "Ironbark": 90, "Innervate": 180},
    256: {"Power Word: Barrier": 180, "Ultimate Penitence": 240, "Evangelism": 90, "Pain Suppression": 180},
    257: {"Divine Hymn": 180, "Apotheosis": 120, "Guardian Spirit": 180, "Halo": 60},
    264: {"Healing Tide Totem": 180, "Ascendance": 180, "Spirit Link Totem": 180},
    270: {"Invoke Chi-Ji, the Red Crane": 120, "Invoke Yu'lon, the Jade Serpent": 120, "Celestial Conduit": 90, "Life Cocoon": 120, "Restoral": 180, "Revival": 180},
    1468: {"Rewind": 240, "Dream Flight": 120, "Time Dilation": 60, "Tip the Scales": 120, "Zephyr": 120},
}
# what saves somebody about to die
SAVES = {"Aura Mastery", "Blessing of Sacrifice", "Lay on Hands", "Tranquility", "Ironbark", "Power Word: Barrier", "Pain Suppression", "Divine Hymn",
         "Guardian Spirit", "Healing Tide Totem", "Spirit Link Totem", "Life Cocoon", "Restoral", "Revival", "Rewind", "Time Dilation"}


def num(v) -> float:
    try:
        return float(v)
    except (TypeError, ValueError):
        return 0.0


def mana(r: list[str]) -> float | None:
    """The share of mana left in a cast's own details; a paladin's say "9|0": Holy Power, then mana."""
    if len(r) < 25 or r[12] != r[1]:
        return None
    kinds = r[22].split("|")
    if MANA not in kinds:
        return None
    i = kinds.index(MANA)
    have, most = r[23].split("|"), r[24].split("|")
    return num(have[i]) / num(most[i]) if i < len(have) and i < len(most) and num(most[i]) else None


def pace(uses: list[float], usual: float) -> float:
    """A cooldown's seconds: the guide's, or the shortest gap really seen (talents; a much shorter one is a second press)."""
    return min([usual, *(b - a for a, b in zip(uses, uses[1:]) if b - a > 0.4 * usual)])


def ready(uses: list[float], every: float, at: float) -> bool:
    before = [u for u in uses if u <= at]
    return not before or at - before[-1] >= every


def healing(rows: list, whose, me: str, healers: set[str], spec: int, start: float, length: float, deaths: list[dict], kill: bool) -> dict:
    """whose(guid): the player behind a pet or totem."""
    done, over = collections.Counter(), collections.Counter()
    mine, spilt, casts, left, dispels = collections.Counter(), collections.Counter(), collections.defaultdict(list), [], 0
    ends: dict[str, float] = {}                                    # the others' mana, at their last cast
    for t, r in rows:
        kind = r[0]
        if kind in HEALS and len(r) > OVER and r[5].startswith(("Player-", "Pet-")):
            src = whose(r[1])
            if src in healers:
                good, lost = num(r[AMOUNT]) - num(r[OVER]), num(r[OVER])
                done[src] += good
                over[src] += lost
                if src == me:
                    mine[r[10]] += good
                    spilt[r[10]] += lost
        elif kind == "SPELL_ABSORBED" and len(r) > 17:             # a shield: its owner and spell are counted from the end
            src = whose(r[-10])
            if src in healers:
                done[src] += num(r[-3])
                if src == me:
                    mine[r[-5]] += num(r[-3])
        elif kind == "SPELL_CAST_SUCCESS" and r[1] in healers and r[1] != me:
            m = mana(r)
            if m is not None:
                ends[r[1]] = m
        elif r[1:2] == [me]:
            if kind == "SPELL_CAST_SUCCESS":
                casts[r[10]].append(t - start)
                m = mana(r)
                if m is not None:
                    left.append((t - start, m))
            elif kind == "SPELL_DISPEL":
                dispels += 1
    share = lambda who: 100 * over[who] / (done[who] + over[who]) if done[who] + over[who] else 0.0                # noqa: E731
    others = sorted(share(h) for h in healers if h != me and done[h] > 0.2 * max(done.values(), default=0))
    spare = sorted(ends.values())
    order = [h for h, _ in done.most_common()]
    table = COOLDOWNS.get(spec, {})
    used = {n: casts[n] for n in table if casts.get(n)}
    every = {n: pace(u, table[n]) for n, u in used.items()}
    wave = length if kill else length - WAVE_S
    could = [{"name": d["name"], "at": d["at"], "ready": [n for n in used if n in SAVES and ready(used[n], every[n], d["at"])]}
             for d in deaths if d["at"] < wave and not d["me"]]
    dry = next((a for a, m in left if m < 0.05), None)
    top = [{"name": n, "pct": round(100 * v / done[me]), "over": round(100 * spilt[n] / (v + spilt[n])) if v + spilt[n] else 0}
           for n, v in mine.most_common(6)] if done[me] else []
    return {"hps": round(done[me] / length), "rank": order.index(me) + 1 if me in order else 0, "healers": len(order),
            "over": round(share(me)), "others_over": round(others[len(others) // 2]) if others else None,
            "waste": [{"name": n, "pct": round(100 * v / (over[me] or 1))} for n, v in spilt.most_common(3) if v], "top": top,
            "mana": {"end": round(100 * left[-1][1]) if left else None, "lowest": round(100 * min(m for _, m in left)) if left else None,
                     "others": round(100 * spare[len(spare) // 2]) if spare else None, "dry": round(dry, 1) if dry is not None else None},
            "cooldowns": [{"name": n, "used": len(u), "max": max(len(u), int(max(0, length - 5) // table[n]) + 1), "at": [round(a, 1) for a in u]} for n, u in used.items()],
            "deaths": [d for d in could if d["ready"]][:4], "dispels": dispels}


def faults(f: dict, clock) -> list[tuple[str, str]]:
    """What to do better, the heaviest first: [(kind, words)]."""
    h, out = f["healing"], []
    if h["deaths"]:
        d = h["deaths"][0]
        rest = len(h["deaths"]) - 1
        out.append(("save", f"{d['name']} died at {clock(d['at'])} with your {' and '.join(d['ready'][:2])} ready" + (f"; {rest} more like it." if rest else ".")))
    m = h["mana"]
    if m["dry"] is not None and m["dry"] < f["seconds"] - 20:
        out.append(("mana", f"Out of mana at {clock(m['dry'])}, {clock(f['seconds'] - m['dry'])} before the end."))
    elif m["end"] is not None and m["others"] is not None and m["end"] >= max(45, m["others"] + 25) and f["seconds"] >= 150:
        out.append(("mana-left", f"{m['end']}% of the mana left at the end, the other healers {m['others']}%: spend it, the costly heals too."))
    for c in h["cooldowns"]:
        if c["max"] - c["used"] >= 1 and c["max"] >= 2 and "Lay on" not in c["name"]:
            out.append(("cooldown", f"{c['name']}: {c['used']} use{'s' if c['used'] > 1 else ''}, {c['max']} would fit."))
    if h["others_over"] is not None and h["over"] >= 30 and h["over"] >= h["others_over"] + 8 and h["waste"]:
        out.append(("overheal", f"{h['over']}% overhealing, the other healers {h['others_over']}%: mostly {h['waste'][0]['name']}."))
    return out
