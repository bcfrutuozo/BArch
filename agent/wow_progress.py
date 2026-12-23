"""The nights put together, for the Armory's Progress tab: every boss tried, with how each try went and the mistakes that come
back, and every arena composition met. From what agent/wow.py keeps. Pure; tests in agent/tests/test_wow_progress.py."""
from __future__ import annotations

import collections

import wow
from wow_specs import SPECS, pretty

KIND = {"died": "Died", "died-bare": "Died with no defensive up", "potion": "No combat potion", "low": "Low on health with no defensive up", "cooldown": "Cooldowns not used enough",
        "power": "Holy Power wasted", "idle": "Stopped casting", "taken": "Hit by what most avoid", "save": "Somebody died with a save ready", "mana": "Out of mana",
        "mana-left": "Mana left over", "overheal": "Too much overhealing", "died-ready": "Died with a defensive ready", "died-held": "Died in crowd control", "trinket": "Trinket not used",
        "partner": "A partner fell first", "control": "Too long in crowd control", "cut": "Interrupted too often"}
TRIES = 40                                      # of a boss, the last ones, to draw


def mistakes(fights: list[dict]) -> list[dict]:
    """The kinds of mistake by how many fights had them; `late`: among the last half, to see them go."""
    ordered = sorted(fights, key=lambda f: f["start"])
    half = ordered[len(ordered) // 2:]
    count = lambda some: collections.Counter(k for f in some for k in {k for k, _ in wow.faults(f)})                # noqa: E731
    everything, late = count(ordered), count(half)
    return [{"kind": k, "name": KIND.get(k, k), "count": n, "of": len(ordered), "late": late[k], "late_of": len(half)}
            for k, n in everything.most_common() if n >= 2 or len(ordered) < 4]


def score(f: dict) -> int:
    return f["healing"]["hps"] if "healing" in f else f["dps"]


def bosses(history: list[dict]) -> list[dict]:
    """[{boss, difficulty, spec, tries, kills...}], the one tried last first."""
    groups: dict[tuple, list] = collections.defaultdict(list)
    for f in history:
        groups[(f.get("who", ""), f.get("spec", wow.RET), f["difficulty"], f["boss"])].append(f)
    out = []
    for (who, spec, difficulty, boss), fights in groups.items():
        fights.sort(key=lambda f: f["start"])
        kills = [f for f in fights if f["kill"]]
        wipes = [f["boss_hp"] for f in fights if not f["kill"] and f["boss_hp"] is not None]
        out.append({"boss": boss, "difficulty": difficulty, "who": who, "spec": pretty(spec)[1], "healer": SPECS.get(spec, ("", "", ""))[2] == "healer",
                    "tries": len(fights), "kills": len(kills), "last": fights[-1]["start"], "closest": 0 if kills else min(wipes, default=None),
                    "best": max(map(score, fights)), "fastest": min((f["seconds"] for f in kills), default=None),
                    "deaths": sum(1 for f in fights if f.get("my_death")), "mistakes": mistakes(fights)[:4],
                    "fights": [{"start": f["start"], "kill": f["kill"], "left": f["boss_hp"], "seconds": f["seconds"], "score": score(f), "rank": f["healing"]["rank"] if "healing" in f else f["rank"],
                                "of": f["healing"]["healers"] if "healing" in f else f["players"], "dead": f["dead"], "died": bool(f.get("my_death")), "tips": wow.tips(f)} for f in fights[-TRIES:]]})
    return sorted(out, key=lambda b: -b["last"])


def arenas(matches: list[dict]) -> dict:
    """The record of each bracket, and against each composition."""
    out = {}
    for name in dict.fromkeys(m["bracket"] for m in reversed(matches)):
        mine = sorted((m for m in matches if m["bracket"] == name), key=lambda m: m["start"])
        versus: dict[str, list] = collections.defaultdict(list)
        for m in mine:
            versus[" + ".join(m["vs"])].append(m)
        record = lambda some: {"won": sum(m["won"] is True for m in some), "lost": sum(m["won"] is False for m in some)}                      # noqa: E731
        rows = []
        for comp, some in versus.items():
            killers = collections.Counter(h["name"] for m in some if m.get("my_death") for h in m["my_death"]["hits"][:1])
            rows.append({"vs": comp, **record(some), "seconds": round(sum(m["seconds"] for m in some) / len(some)), "died": sum(1 for m in some if m.get("my_death")),
                         "control": round(sum(m["control"]["seconds"] for m in some) / len(some)), "killer": killers.most_common(1)[0][0] if killers else ""})
        out[name] = {**record(mine), "matches": len(mine), "versus": sorted(rows, key=lambda r: (-(r["won"] + r["lost"]), -r["lost"], r["vs"])), "mistakes": mistakes(mine)[:5],
                     "ratings": [m["rating"] for m in mine if m["rating"]][-TRIES:],
                     "last": [{"start": m["start"], "won": m["won"], "vs": " + ".join(m["vs"]), "seconds": m["seconds"], "round": m["round"], "tips": wow.tips(m)} for m in mine[-12:]][::-1]}
    return out


def told(history: list[dict], matches: list[dict]) -> dict:
    return {"ok": True, "bosses": bosses(history), "arenas": arenas(matches), "mistakes": mistakes(history)[:6], "fights": len(history)}
