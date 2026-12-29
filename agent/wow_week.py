#!/usr/bin/env python3
"""The Armory's week: World of Warcraft resets every Tuesday, and what the best play is read again then, for every spec of the
game, kept, and compared with the week before.

    wow_week.py update [--force]     reads the week when it is not kept yet (JSON lines: progress, then done), brings
                                     SimulationCraft up to date and simulates again the characters that were simulated.
                                     Exit 75: the sites cannot be reached now
    wow_week.py show [--spec class/spec] [--mode raid|mm|solo|2v2|3v3|blitz]
                                     what is kept: the changes of a spec, its best pieces and how every spec moved

From murlok.io (top 50 in Mythic+ and in each PvP bracket) and, for raid, Method's guide and the profile SimulationCraft
ships: no site publishes a top 50 of raiders to programs. One page a second to each. Kept in ~/.local/state/barch/wow/weeks/.
Pure up to "running"; tests in agent/tests/test_wow_week.py.
"""
from __future__ import annotations

import argparse
import concurrent.futures
import gzip
import json
import os
import subprocess
import sys
import threading
import time
from datetime import datetime, timedelta, timezone
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))       # python3 -I leaves it out
import wow_armory as armory  # noqa: E402
import wow_sim  # noqa: E402
import wow_simc  # noqa: E402

WEEKS = armory.STATE / "weeks"
KEEP = 26                      # weeks kept
RESET = {"us": (1, 15), "eu": (2, 4)}                       # weekday (Monday 0) and hour, UTC
BRACKET = {"mm": "m+", "solo": "solo", "2v2": "2v2", "3v3": "3v3", "blitz": "blitz"}
MOVED = 8                      # of 50 players: fewer than this changing their minds is chance
WORTH = 1.0                    # % of damage between two weeks' simulations worth telling
PACE = 1.0                     # seconds between two pages of a site


# ---- one week ----

def last_reset(now: float, region: str = "us") -> datetime:
    day, hour = RESET.get(region, RESET["us"])
    t = datetime.fromtimestamp(now, timezone.utc)
    at = (t - timedelta(days=(t.weekday() - day) % 7)).replace(hour=hour, minute=0, second=0, microsecond=0)
    return at if at <= t else at - timedelta(days=7)


def brief(best: dict) -> dict:
    """What is kept of a top 50."""
    few = lambda rows, n: [{k: r[k] for k in ("name", "id", "icon", "count") if k in r} for r in rows[:n]]         # noqa: E731
    return {"slots": {k: few(v, 4) for k, v in best["slots"].items()}, "enchants": {k: few(v, 2) for k, v in best["enchants"].items()},
            "gems": {k: few(v, 2) for k, v in best["gems"].items()}, "embellishments": few(best["embellishments"], 4),
            "stats": {k: v["rating"] for k, v in best["stats"].items()}, "order": best["order"], "hero": best["hero"],
            "talents": {t["name"]: t["count"] for k, v in best["talents"].items() if not k.endswith("Hero Talents") for t in v}}


def raid_brief(guide: dict, season: dict) -> dict:
    """The same for raid, out of the guide and the simulator's profile: no counts."""
    rows = guide["lists"].get("raid") or guide["lists"].get("all") or []
    slots: dict[str, list] = {}
    for r in rows:
        slots.setdefault(r["slot"], []).append({"name": r["name"], "id": r["id"]})
    stats = season.get("stats") or {}
    return {"slots": slots, "enchants": {k: v["best"][:1] for k, v in guide["enchants"].items()}, "gems": {"Prismatic": guide["gems"][:2]} if guide["gems"] else {},
            "embellishments": [], "stats": stats, "order": sorted(stats, key=lambda k: -stats[k]) if any(stats.values()) else [], "hero": {}, "talents": {},
            "builds": {b["name"]: b["code"] for b in guide["builds"] if "raid" in b["for"]},
            "carry": {o["kind"]: [i["name"] for i in o["items"]] for o in guide["consumables"]["list"]},
            "profile": season.get("talents", ""), "date": guide["date"]}


# ---- two weeks ----

def swapped(was: list[dict], now: list[dict]) -> tuple[dict, dict] | None:
    """The new first of a list and the one it passed, when enough players moved. Without counts, any other name is news."""
    if not was or not now or was[0]["name"] == now[0]["name"]:
        return None
    if "count" in now[0] and "count" in was[0]:
        before = next((x["count"] for x in was if x["name"] == now[0]["name"]), 0)
        after = next((x["count"] for x in now if x["name"] == was[0]["name"]), 0)
        if max(now[0]["count"] - before, was[0]["count"] - after) < MOVED:
            return None
    return now[0], was[0]


def compared(was: dict, now: dict, mode: str) -> list[dict]:
    """What changed in a spec from one week to the other, the heaviest first: [{kind, title, why}]."""
    out = []
    say = lambda weight, kind, title, why, **more: out.append((weight, {"kind": kind, "title": title, "why": why, **more}))        # noqa: E731
    share = lambda x: f" ({x['count']} of 50)" if x.get("count") else ""                                            # noqa: E731
    raid = mode == "raid"
    if was["hero"] and now["hero"]:
        a, b = max(was["hero"], key=was["hero"].get), max(now["hero"], key=now["hero"].get)
        if a != b and now["hero"][b] - was["hero"].get(b, 0) >= MOVED:
            say(100, "talents", f"Hero talents: {b} instead of {a}", f"{now['hero'][b]} of 50 play it; last week {was['hero'].get(b, 0)}.")
    for name, code in now.get("builds", {}).items():
        old = was.get("builds", {}).get(name)
        if old is None or wow_sim.build(old) != wow_sim.build(code):
            say(90, "talents", f"New build: {name}" if old is None else f"Build changed: {name}", "Method's guide; copy it in the Talents tab.")
    if raid and was.get("profile") and now.get("profile") and wow_sim.build(was["profile"]) != wow_sim.build(now["profile"]):
        say(60, "talents", "SimulationCraft's raid build changed", "The Simulation tab already tries the new one.")
    up = {n: c - was["talents"].get(n, 0) for n, c in now["talents"].items()} if was["talents"] and now["talents"] else {}
    down = {n: now["talents"].get(n, 0) - c for n, c in was["talents"].items()} if up else {}
    more = sorted((n for n, d in up.items() if d >= MOVED), key=lambda n: -up[n])[:4]
    less = sorted((n for n, d in down.items() if d <= -MOVED), key=lambda n: down[n])[:4]
    if more or less:
        say(80, "talents", "Talents moved", "; ".join(filter(None, ["More: " + ", ".join(f"{n} (+{up[n]})" for n in more) if more else "", "Less: " + ", ".join(f"{n} ({down[n]})" for n in less) if less else ""])) + ".", talents=more + less)
    if was["order"] and now["order"] and was["order"] != now["order"]:
        say(70, "stats", "Stat order: " + " > ".join(now["order"]), "Last week: " + " > ".join(was["order"]) + ".")
    a, b = sum(was["stats"].values()), sum(now["stats"].values())
    if a and b:
        for stat in now["stats"]:
            d = 100 * (now["stats"][stat] / b - was["stats"].get(stat, 0) / a)
            if abs(d) >= 4:
                say(65, "stats", f"{'More' if d > 0 else 'Less'} {stat}", f"From {100 * was['stats'].get(stat, 0) / a:.0f}% to {100 * now['stats'][stat] / b:.0f}% of the secondary stats.")
    for key, kind, weight in (("slots", "item", 50), ("enchants", "enchant", 40), ("gems", "gem", 35)):
        for slot, rows in now[key].items():
            old = was[key].get(slot, [])
            if slot in ("Rings", "Trinkets") and key == "slots":                 # two are worn: news is who enters the pair
                pair, before = [r["name"] for r in rows[:2]], [r["name"] for r in old[:2]]
                new, gone = [r for r in rows[:2] if r["name"] not in before], [r for r in old[:2] if r["name"] not in pair]
                moves = [s for n, g in zip(new, gone) if (s := swapped([g, *[r for r in old if r is not g]], [n, *[r for r in rows if r is not n]]))]
            else:
                moves = [s] if (s := swapped(old, rows)) else []
            for n, g in moves:
                say(weight + n.get("count", 0) / 10, kind, f"{slot if slot != 'Prismatic' else 'Gems'}: {n['name']}{share(n)}", f"{'The guide had' if raid else 'Last week'}: {g['name']}{share(g)}.", item=n)
    s = swapped(was["embellishments"], now["embellishments"])
    if s:
        say(45, "item", f"Embellishment: {s[0]['name']}{share(s[0])}", f"Last week: {s[1]['name']}{share(s[1])}.", item=s[0])
    for kind, names in now.get("carry", {}).items():
        old = was.get("carry", {}).get(kind)
        if old and names and set(old) != set(names):
            say(30, "carry", f"{kind}: {', '.join(names)}", f"The guide had: {', '.join(old)}.")
    return [x for _, x in sorted(out, key=lambda x: -x[0])]


def simulated(was: dict | None, now: dict | None) -> list[dict]:
    """What the simulations of my own gear say now that they did not last week."""
    out, before = [], {f["id"]: f for f in (was or {}).get("fights", [])}
    for f in (now or {}).get("fights", []):
        old = before.get(f["id"])
        if not old or f["gain"] < max(WORTH, f["error"]):
            continue
        same = wow_sim.build(old["talents"]["code"]) == wow_sim.build(f["talents"]["code"]) and [c["name"] for c in old["changes"]] == [c["name"] for c in f["changes"]]
        if not same:
            what = ([f"talents {f['talents']['name']}"] if f["talents"]["change"] else []) + [f"{c['slot']}: {c['name']}" for c in f["changes"]]
            out.append({"kind": "sim", "title": f"{f['name']}: +{f['gain']:.1f}% with other {'talents' if not f['changes'] else 'pieces' if not f['talents']['change'] else 'talents and pieces'}", "why": ", ".join(what) + ".", "items": f["changes"]})
    return out


def moves(was: dict, now: dict, mode: str) -> dict[str, list[dict]]:
    """Every spec's place in its role, and how many it climbed: {role: [{spec, place, up}]}."""
    out = {}
    for role in ("dps", "healer", "tank"):
        order, old = now.get("meta", {}).get(f"{role}/{mode}", []), was.get("meta", {}).get(f"{role}/{mode}", [])
        if order:
            out[role] = [{"name": n, "id": ident(n), "place": i + 1, "up": old.index(n) - i if n in old else 0} for i, n in enumerate(order)]
    return out


def ident(pretty: str) -> str:
    """"Beast Mastery Hunter" -> "hunter/beast-mastery"."""
    return next((f"{c}/{s}" for c, s in armory.ROLE if f"{s} {c}".replace("-", " ").lower() == pretty.lower()), "")


# ---- kept ----

def kept() -> list[Path]:
    return sorted(WEEKS.glob("????-??-??.json.gz"), reverse=True)


def load(path: Path) -> dict:
    return json.loads(gzip.decompress(path.read_bytes()))


def save(path: Path, week: dict):
    path.parent.mkdir(parents=True, exist_ok=True)
    tmp = path.with_suffix(f".{os.getpid()}.tmp")
    tmp.write_bytes(gzip.compress(json.dumps(week, ensure_ascii=False).encode()))
    tmp.replace(path)


def mine() -> list[tuple[str, str, str]]:
    """What I play: (character, class/spec, raid's or PvP's gear), from the sets seen."""
    try:
        everyone = json.loads((armory.STATE / "sets.json").read_text(encoding="utf-8"))
    except (OSError, ValueError):
        return []
    out = []
    for who, sets in everyone.items():
        for k, s in sets.items():
            cls = s.get("class") or next((c for c, sp in armory.ROLE if sp == s["spec"] and sum(1 for _, x in armory.ROLE if x == sp) == 1), "")
            if cls:
                out.append((who, f"{cls}/{s['spec']}", k.split("/")[1]))
    return out


def show(spec: str, mode: str) -> dict:
    now = last_reset(time.time(), armory.region())
    paths = kept()
    week, before = load(paths[0]) if paths else None, load(paths[1]) if len(paths) > 1 else None
    out = {"ok": True, "due": not paths or paths[0].name[:10] < now.strftime("%Y-%m-%d"), "week": week["week"] if week else "", "at": week["at"] if week else 0,
           "before": before["week"] if before else "", "next": int((now + timedelta(days=7)).timestamp()), "spec": spec, "mode": mode,
           "specs": [{"id": f"{c}/{s}", "name": f"{s} {c}".replace("-", " ").title(), "role": r} for (c, s), r in sorted(armory.ROLE.items())],
           "changes": [], "abilities": {}, "sims": [], "best": None, "moves": {}, "missing": []}
    if week:
        out["abilities"] = armory.abilities(*spec.split("/"))
        k = f"{spec}/{mode}"
        out |= {"best": week["specs"].get(k), "missing": week["missing"], "moves": moves(before or {}, week, "mm" if mode == "raid" else mode), "sims": week.get("sims", {}) if before else {}}
        if before and k in week["specs"] and k in before["specs"]:
            out["changes"] = compared(before["specs"][k], week["specs"][k], mode)
    return out


# ---- running ----

class Sites:
    """Pages of a site, one at a time and not in a hurry; what this week already brought is not asked again."""
    def __init__(self, keep: float):
        self.keep, self.locks, self.last = keep, {}, {}

    def __call__(self, url: str) -> str:
        site = url.split("/")[2]
        with self.locks.setdefault(site, threading.Lock()):
            time.sleep(max(0, self.last.get(site, 0) + PACE - time.time()))
            begin, copy = time.time(), armory.copy_of(url)
            page = armory.quiet(armory.fetch, url, self.keep)
            when = copy.stat().st_mtime if copy.exists() else 0
            if when >= begin - 1 or not page:                   # asked for, not from the disk
                self.last[site] = time.time()
            return page if when >= begin - self.keep - 60 else ""        # an older copy is not this week's


SAMPLE = "https://murlok.io/paladin/retribution/m+"


def reachable() -> bool:
    try:
        armory.download(SAMPLE)                                 # not fetch(): an old copy would say yes with no network
        return True
    except OSError:
        return False


def understood():
    """One page first: a site that changed its pages is told before the simulator is built and 250 of them are asked."""
    best = armory.read_murlok(armory.download(SAMPLE))
    if not (best["slots"] and best["talents"] and best["stats"]):
        raise ValueError("murlok.io changed its pages: nothing read, the week before stays")


def read_week(reset: datetime, say) -> dict:
    sites = Sites(time.time() - reset.timestamp())
    specs, meta, missing = {}, {}, []
    jobs = [("top", c, s, m) for c, s in armory.ROLE for m in BRACKET] + [("meta", r, m, "") for r in ("dps", "healer", "tank") for m in BRACKET] \
        + [("guide", c, s, "raid") for c, s in armory.ROLE]

    def read(job):
        what, a, b, m = job
        if what == "meta":
            page = sites(f"https://murlok.io/rankings/specs/{a}/{BRACKET[b]}")
            return job, armory.read_meta(page) if page else []
        if what == "top":
            page = sites(f"https://murlok.io/{a}/{b}/{BRACKET[m]}")
            best = armory.read_murlok(page) if page else None
            return job, brief(best) if best and best["slots"] else None
        base = f"https://www.method.gg/guides/{b}-{a}"
        pages = [sites(base + x) for x in ("/stats-races-and-consumables", "/gearing", "", "/talents")]
        guide = armory.read_method(*pages) if any(pages) else None
        return job, raid_brief(guide, wow_simc.season_profile(a, b)) if guide and (guide["lists"] or guide["builds"]) else None

    with concurrent.futures.ThreadPoolExecutor(4) as pool:           # two sites, one page at a time each
        for n, done in enumerate(concurrent.futures.as_completed([pool.submit(read, j) for j in jobs]), 1):
            (what, a, b, m), got = done.result()
            if what == "meta":
                meta[f"{a}/{b}"] = got
            elif got:
                specs[f"{a}/{b}/{m}"] = got
            if not got:
                missing.append("/".join(filter(None, (what, a, b, m))))
            say(n, len(jobs) + 1, f"{b} {a}".replace("-", " ").title() if what != "meta" else "The rankings")
    say(len(jobs), len(jobs) + 1, "the pieces' numbers")
    number(specs)
    return {"week": reset.strftime("%Y-%m-%d"), "at": int(time.time()), "specs": specs, "meta": meta, "missing": sorted(missing)}


def unnumbered(specs: dict) -> list[dict]:
    """The pieces of the top 50s still without a number (raid's come with theirs, out of the guide)."""
    return [r for k, v in specs.items() if not k.endswith("/raid") for r in armory.worn_of(v) if not r.get("id")]


def number(specs: dict):
    def search(url: str) -> str:
        if not armory.copy_of(url).exists():                    # a name never asked: one a second here too
            time.sleep(PACE)
        return armory.fetch(url, 30 * 24 * 3600)

    armory.identify(unnumbered(specs), search)


def finish_numbers(path: Path):
    """What Wowhead did not answer when the week was read is asked again, the next time the timer runs."""
    week = load(path)
    before = len(unnumbered(week["specs"]))
    lock = before and held(WEEKS / "updating")
    if lock:
        with lock:
            number(week["specs"])
            if len(unnumbered(week["specs"])) < before:
                save(path, week)


def newer_simulator():
    """Its data follow the game's hotfixes. Windows builds it with BArch Control: the compiler needs its environment."""
    if sys.platform == "win32" or not wow_simc.binary().exists():
        return
    cores = wow_sim.spare_cores()
    how = {"preexec_fn": lambda: os.sched_setaffinity(0, cores)} if cores else {}
    subprocess.run([sys.executable, "-I", wow_simc.__file__, "update"], check=False, capture_output=True, timeout=1500, **how)


def again(say, step: tuple[int, int]) -> dict:
    """The simulations already asked for, with the new data: {"realm/name class/spec": [what changed]}."""
    out = {}
    for who, spec, kind in mine():
        path = wow_sim.kept(who, spec.split("/")[1])
        if kind != "pve" or not path.exists() or not wow_simc.binary().exists():
            continue
        say(*step, f"simulating {who.split('/')[1].capitalize()} again")
        try:
            old = json.loads(path.read_text(encoding="utf-8"))
            out[f"{who} {spec}"] = simulated(old, wow_sim.run(who, spec.split("/")[1], "", [], lambda *_: None))
        except (OSError, ValueError, KeyError) as e:
            print(f"wow_week: {who}: {e}", file=sys.stderr)
    return out


def news(week: dict, before: dict | None) -> list[str]:
    """The notification: a line for each spec I play that changed."""
    lines = []
    for who, spec, kind in mine():
        name = spec.split("/")[1].replace("-", " ").capitalize()
        sims = week.get("sims", {}).get(f"{who} {spec}", []) if before and kind == "pve" else []
        found = [x["title"] for x in sims]
        for mode in (("raid", "mm") if kind == "pve" else ("solo", "2v2", "3v3")):
            k = f"{spec}/{mode}"
            if before and k in week["specs"] and k in before["specs"]:
                found += [f"{armory.MODES[mode]}: {x['title']}" for x in compared(before["specs"][k], week["specs"][k], mode)[:2]]
        if found:
            lines.append(f"{who.split('/')[1].capitalize()}, {name}: " + "; ".join(found[:3]))
    return lines


def held(path: Path):
    """The file, locked until it is closed, or None when another process holds it. The system lets go of it when that
    process ends, however it ends: a window closed halfway leaves nothing behind."""
    f = path.open("a+b")
    try:
        if sys.platform == "win32":
            import msvcrt
            f.seek(0)
            msvcrt.locking(f.fileno(), msvcrt.LK_NBLCK, 1)
        else:
            import fcntl
            fcntl.flock(f, fcntl.LOCK_EX | fcntl.LOCK_NB)
    except OSError:
        f.close()
        return None
    return f


def update(force: bool, say) -> dict:
    reset = last_reset(time.time(), armory.region())
    path = WEEKS / f"{reset:%Y-%m-%d}.json.gz"
    if path.exists() and not force:
        finish_numbers(path)
        return {"week": path.name[:10], "new": False, "news": []}
    if not reachable():
        return {}
    WEEKS.mkdir(parents=True, exist_ok=True)
    lock = held(WEEKS / "updating")                             # the timer and the open window at the same time
    if not lock:
        return {}
    with lock:
        return read_and_keep(reset, path, say)


def read_and_keep(reset: datetime, path: Path, say) -> dict:
    understood()
    newer_simulator()                                           # first: the raid profile comes from its source
    week = read_week(reset, say)
    if len(week["missing"]) > len(week["specs"]):
        raise ValueError(f"most pages could not be read ({len(week['missing'])}): nothing kept, the week before stays")
    save(path, week)                                            # before the simulations, which take minutes
    say(1, 1, "simulating again")
    week["sims"] = again(say, (1, 1))
    save(path, week)
    for old in kept()[KEEP:]:
        old.unlink()
    before = next((load(p) for p in kept() if p.name < path.name), None)
    return {"week": week["week"], "new": True, "missing": week["missing"], "news": news(week, before)}


def main(argv: list[str]) -> int:
    p = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    p.add_argument("what", choices=("update", "show"))
    p.add_argument("--force", action="store_true")
    p.add_argument("--spec", default="paladin/retribution")
    p.add_argument("--mode", choices=list(armory.MODES), default="raid")
    a = p.parse_args(argv)
    sys.stdout.reconfigure(encoding="utf-8")
    say = lambda event: print(json.dumps(event, ensure_ascii=False), flush=True)                                  # noqa: E731
    try:
        if a.what == "show":
            say(show(a.spec, a.mode))
            return 0
        done = update(a.force, lambda n, of, text: say({"type": "progress", "done": n, "of": of, "text": text}))
        if not done:
            say({"type": "error", "error": "the sites cannot be reached now, or it is being read already"})
            return 75
        say({"type": "done", **done})
    except (OSError, ValueError, KeyError) as e:
        say({"type": "error", "ok": False, "error": f"{type(e).__name__}: {e}"})
        return 1
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
