"""An arena match, from the combat log's lines (agent/wow.py): who won, against what, what killed me and what I still had, how
long I was controlled. Pure; tests in agent/tests/test_wow_arena.py.

The log says ARENA_MATCH_START (map, _, bracket, _) and ARENA_MATCH_END (the team that won, seconds, the rating of each team).
A Solo Shuffle starts again at each round and ends once: the rounds in between are told by who died."""
from __future__ import annotations

import collections

DAMAGE = {"SPELL_DAMAGE": 31, "SPELL_PERIODIC_DAMAGE": 31, "RANGE_DAMAGE": 31, "SWING_DAMAGE": 28}
HEALS = {"SPELL_HEAL", "SPELL_PERIODIC_HEAL"}
# what saves me, and its seconds (the guides'); two uses closer than that shorten it
SAVES = {"Divine Shield": 300, "Divine Protection": 60, "Shield of Vengeance": 90, "Blessing of Protection": 300, "Blessing of Sacrifice": 120, "Lay on Hands": 600}
ALWAYS = {"paladin": {"Divine Shield"}}         # every one of the class has it: ready even if never seen pressed
TRINKETS = {"Gladiator's Medallion", "Adaptation", "Will to Survive"}
CONTROL = set("""Hammer of Justice|Repentance|Blinding Light|Polymorph|Ring of Frost|Dragon's Breath|Cyclone|Mighty Bash|Maim|Rake|Incapacitating Roar|Fear|
Howl of Terror|Mortal Coil|Shadowfury|Axe Toss|Psychic Scream|Psychic Horror|Mind Control|Dominate Mind|Silence|Holy Word: Chastise|Kidney Shot|Cheap Shot|Sap|
Blind|Gouge|Garrote - Silence|Hex|Static Charge|Freezing Trap|Intimidation|Scatter Shot|Binding Shot|Paralysis|Leg Sweep|Song of Chi-Ji|Storm Bolt|Shockwave|
Intimidating Shout|Chaos Nova|Imprison|Fel Eruption|Sigil of Misery|Sigil of Silence|Strangulate|Asphyxiate|Blinding Sleet|Sleep Walk|Terror of the Skies|
Lightning Lasso|Sundering|Haymaker|Quaking Palm|War Stomp""".replace("\n", "").split("|"))


def num(v) -> float:
    try:
        return float(v)
    except (TypeError, ValueError):
        return 0.0


def bracket(name: str) -> str:
    n = name.lower()
    return "solo" if "shuffle" in n else "2v2" if "2v2" in n else "3v3" if "3v3" in n else "skirmish" if "skirmish" in n else name


def together(spans: list[tuple[float, float]]) -> float:
    """Seconds covered by spans that may overlap."""
    total, end = 0.0, -1.0
    for a, b in sorted(spans):
        total += max(0.0, b - max(a, end))
        end = max(end, b)
    return total


def analyze(rows: list, whose, me: str, specs: dict[str, int], teams: dict[str, str], pretty, seen: set[str] = frozenset(), round_: int = 0) -> dict | None:
    """rows: [(seconds, fields)], the last one the match's end or, for a round, its last line. pretty(spec id): (class, name)."""
    start, first = rows[0]
    end, last = rows[-1]
    length = max(1.0, end - start)
    names = {}
    damage, healed, casts = collections.Counter(), collections.Counter(), collections.defaultdict(list)
    hits, deaths, control, up, cut, kicked = [], [], [], {}, [], 0
    for t, r in rows:
        at, kind = t - start, r[0]
        if len(r) > 6:
            for g, n in ((r[1], r[2]), (r[5], r[6])):
                if g.startswith("Player-") and n and n != "nil" and kind != "COMBATANT_INFO":
                    names[g] = n.split("-")[0]
        if kind in DAMAGE and len(r) > DAMAGE[kind]:
            src, amount = whose(r[1]), num(r[DAMAGE[kind]])
            if teams.get(src) != teams.get(r[5]):
                damage[src] += amount
            if r[5] == me and src != me:
                hits.append((at, "Melee" if kind == "SWING_DAMAGE" else r[10], src, amount))
        elif kind in HEALS and len(r) > 33:
            healed[whose(r[1])] += num(r[31]) - num(r[33])
        elif kind == "UNIT_DIED" and r[5].startswith("Player-") and r[-1] != "1":
            deaths.append({"guid": r[5], "at": round(at, 1)})
        elif kind == "SPELL_CAST_SUCCESS" and r[1] == me and len(r) > 10:
            casts[r[10]].append(at)
        elif kind == "SPELL_INTERRUPT" and len(r) > 13:
            if r[5] == me:
                cut.append({"at": round(at, 1), "spell": r[13], "by": r[1]})
            elif whose(r[1]) == me:
                kicked += 1
        if kind in ("SPELL_AURA_APPLIED", "SPELL_AURA_REMOVED") and r[5] == me and len(r) > 10 and r[10] in CONTROL and teams.get(whose(r[1])) != teams.get(me):
            if kind.endswith("APPLIED"):
                up.setdefault(r[10], (at, whose(r[1])))
            elif r[10] in up:
                a, who = up.pop(r[10])
                control.append({"name": r[10], "at": round(a, 1), "s": round(at - a, 1), "by": who})
    control += [{"name": n, "at": round(a, 1), "s": round(length - a, 1), "by": who} for n, (a, who) in up.items()]
    mine = teams.get(me)
    if mine is None or me not in specs:
        return None
    foes, friends = [g for g, t in teams.items() if t != mine], [g for g, t in teams.items() if t == mine and g != me]
    label = lambda g: pretty(specs[g])[1] if g in specs else "somebody"                                             # noqa: E731
    fallen = [{"name": names.get(d["guid"], "?"), "spec": label(d["guid"]), "at": d["at"], "side": "me" if d["guid"] == me else "ours" if teams.get(d["guid"]) == mine else "theirs"}
              for d in deaths if d["guid"] in teams]
    over = last[0] == "ARENA_MATCH_END"
    if over and not round_:
        won = last[1] == mine if last[1] in ("0", "1") else None
    else:
        won = fallen[-1]["side"] == "theirs" if fallen else None              # a round of the shuffle ends with a death
    ratings = [int(num(x)) for x in last[3:5]] if over else []
    rating = ratings[int(mine)] if len(ratings) == 2 and mine in ("0", "1") else 0
    cls = pretty(specs[me])[0]
    known = {n for n in SAVES if n in casts} | (seen & set(SAVES)) | ALWAYS.get(cls, set())
    every = {n: min([SAVES[n], *(b - a for a, b in zip(casts[n], casts[n][1:]) if b - a > 20)]) for n in known}
    out = {"arena": True, "start": int(start), "seconds": round(length), "bracket": bracket(first[3] if len(first) > 3 else ""), "round": round_, "map": first[1],
           "won": won, "rating": rating, "spec": specs[me], "who": names.get(me, ""), "dps": round(damage[me] / length), "hps": round(healed[me] / length),
           "vs": sorted(label(g) for g in foes), "with": sorted(label(g) for g in friends), "deaths": fallen[:6],
           "saves": [{"name": n, "at": [round(a, 1) for a in casts[n]]} for n in SAVES if casts.get(n)], "trinket": [round(a, 1) for n in TRINKETS for a in casts.get(n, [])],
           "control": {"seconds": round(together([(c["at"], c["at"] + c["s"]) for c in control]), 1), "times": len(control),
                       "longest": [{**c, "by": label(c["by"])} for c in sorted(control, key=lambda c: -c["s"])[:3]]},
           "cut": len(cut), "kicked": kicked}
    died = next((d for d in fallen if d["side"] == "me"), None)
    if died:
        by, who = collections.Counter(), collections.Counter()
        for at, spell, src, amount in hits:
            if died["at"] - 8 <= at <= died["at"] + 0.5:
                by[spell] += amount
                who[src] += amount
        out["my_death"] = {"at": died["at"], "hits": [{"name": n, "amount": int(v)} for n, v in by.most_common(4)], "by": label(who.most_common(1)[0][0]) if who else "",
                           "ready": [n for n in SAVES if n in known and (not [u for u in casts[n] if u <= died["at"]] or died["at"] - [u for u in casts[n] if u <= died["at"]][-1] >= every[n])],
                           "held": next((c["name"] for c in control if c["at"] <= died["at"] - 0.2 and c["at"] + c["s"] >= died["at"] - 1), "")}
    return out


def faults(f: dict, clock) -> list[tuple[str, str]]:
    """What to do better, the heaviest first: [(kind, words)]."""
    out, d, c = [], f.get("my_death"), f["control"]
    if d:
        what = " and ".join(h["name"] for h in d["hits"][:2]) or "damage"
        words = f"You died at {clock(d['at'])} to {what}" + (f" ({d['by']})" if d["by"] else "")
        if d["ready"]:
            out.append(("died-ready", f"{words}, with {' and '.join(d['ready'][:2])} ready."))
        else:
            out.append(("died", words + "."))
        if d["held"]:
            out.append(("died-held", f"You were in {d['held']} when you died: keep the trinket or a defensive for before it." if f["trinket"] else f"You died in {d['held']} with the trinket unused."))
    if not f["trinket"] and c["seconds"] >= 6 and not (d and d["held"]):
        out.append(("trinket", f"The trinket was never used, in {c['seconds']:.0f} s of crowd control."))
    ours = next((x for x in f["deaths"] if x["side"] == "ours"), None)
    if f["won"] is False and ours and not d:
        out.append(("partner", f"{ours['name']} ({ours['spec']}) fell first, at {clock(ours['at'])}: a Blessing there may turn it." if f["saves"] or f["spec"] in (65, 66, 70) else f"{ours['name']} ({ours['spec']}) fell first, at {clock(ours['at'])}."))
    if c["longest"] and c["seconds"] >= 0.2 * f["seconds"]:
        x = c["longest"][0]
        out.append(("control", f"Controlled for {c['seconds']:.0f} s of {clock(f['seconds'])}, the longest {x['name']} ({x['by']}), {x['s']:.0f} s."))
    if f["cut"] >= 3:
        out.append(("cut", f"Interrupted {f['cut']} times: fake a cast now and then."))
    return out
