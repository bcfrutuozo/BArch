#!/usr/bin/env python3
"""barch armory sim: SimulationCraft (wow_simc.py) over every set that can be made of what the character owns, for each
kind of fight, with the talents saved in the game and the guide's builds, the consumables and the worth of each stat.

    wow_sim.py run [--character realm/name] [--spec slug] [--paste | --file path] [--only id,id]
                          JSON lines: {"type": "progress", ...}, then {"type": "done", "result": {...}} (kept for `last`).
                          --paste reads the text of /simc on stdin in place of the game's file, --file from a file
    wow_sim.py last [--character realm/name] [--spec slug]
                          the last result, and what there is to simulate now

The gear comes from BArch Export (wow_addon), which the game writes at /reload and logout, from a pasted /simc, or, with
neither, from the last pull in the combat log (what is worn, no bags). For each fight: the loadouts first, then every
combination (when there are more than MOST, the pieces that lose most on their own are left out, and the result says so),
and the best ones again and again, fewer and more precisely each time (SIEVE). A piece without enchantment or gem is simulated with those of the piece worn.
Pure up to "running"; tests in agent/tests/test_wow_sim.py.
"""
from __future__ import annotations

import argparse
import itertools
import json
import math
import os
import re
import signal
import subprocess
import sys
import tempfile
import time
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))       # python3 -I leaves it out
import wow_armory as armory  # noqa: E402
import wow_simc  # noqa: E402

MOST = 2500                    # combinations simulated per fight
# how it is looked for: the simulator checks its error every 100 iterations unless told, far more than the first pass needs
SIEVE = ((1.8, 300), (0.8, 50), (0.35, 6))       # target error (% of the damage) and how many go on; the last ones run at FINE
FINE = 0.12
GUESSES = 60                   # the best sets by the sum of their pieces are never lost in the first, noisy pass
TURNS = 4000                   # and for the worth of the stats, which a target error makes ten times longer
NOISY = {"dungeon": 3.0, "adds": 3.0}         # these vary far more: the same precision would take ten times as long
CLOSE = 0.5                    # % of damage: sets closer than this are the same, and the one with fewer changes is told
IDLE = 0.15                    # % a piece has to bring to be worth putting on
TOP = 90                       # the guides' builds spend the points of this level
TOO_LOW = 30                   # item levels under what is worn: not a candidate

FIGHTS = [  # id, group, name, options
    ("boss", "raid", "Raid boss, one target", ["fight_style=Patchwerk", "max_time=300"]),
    ("move", "raid", "Raid boss with movement", ["fight_style=LightMovement", "max_time=300"]),
    ("two", "raid", "Raid boss, two targets", ["fight_style=Patchwerk", "max_time=300", "desired_targets=2"]),
    ("adds", "raid", "Raid boss with waves of adds", ["fight_style=HecticAddCleave", "max_time=300"]),
    ("dungeon", "mm", "Mythic+, a stretch of dungeon", ["fight_style=DungeonSlice"]),
    ("trash", "mm", "Mythic+ trash, five targets", ["fight_style=Patchwerk", "max_time=60", "desired_targets=5"]),
    ("pull", "mm", "Mythic+ big pull, ten targets", ["fight_style=Patchwerk", "max_time=60", "desired_targets=10"]),
    ("mmboss", "mm", "Mythic+ boss, one target", ["fight_style=Patchwerk", "max_time=150"])]
SLOT = {"head": "head", "neck": "neck", "shoulder": "shoulders", "back": "back", "chest": "chest", "wrist": "wrists", "hand": "hands",
        "waist": "waist", "leg": "legs", "foot": "feet", "leftFinger": "finger1", "rightFinger": "finger2", "leftTrinket": "trinket1",
        "rightTrinket": "trinket2", "weapon": "main_hand", "offhand": "off_hand"}
LABEL = {SLOT[k]: label for k, _, _, label in armory.SLOTS}
SAVED = "WTF/Account/*/SavedVariables/BArchExport.lua"
SAME = {"shoulder": "shoulders", "wrist": "wrists", "hand": "hands", "leg": "legs", "foot": "feet"}
PAIRS = {"finger": ("finger1", "finger2"), "trinket": ("trinket1", "trinket2")}
ARMOR = {"cloth": 1, "leather": 2, "mail": 3, "plate": 4}
WEARS = {"mage": 1, "priest": 1, "warlock": 1, "rogue": 2, "druid": 2, "monk": 2, "demon-hunter": 2, "hunter": 3, "shaman": 3, "evoker": 3,
         "warrior": 4, "paladin": 4, "death-knight": 4}
INTELLECT = {("druid", "balance"), ("shaman", "elemental")}
STRENGTH = {"warrior", "paladin", "death-knight"}
MAIN = {"str": {4, 71, 72, 74}, "agi": {3, 71, 72, 73}, "int": {5, 71, 73, 74}}
STATS = {"Crit": "Critical Strike", "Haste": "Haste", "Mastery": "Mastery", "Vers": "Versatility"}
POTIONS = {"lights_potential_2": "Light's Potential", "potion_of_recklessness_2": "Potion of Recklessness",
           "draught_of_rampant_abandon_2": "Draught of Rampant Abandon", "liquid_luster_2": "Liquid Luster"}
FLASKS = {"flask_of_the_magisters_2": "Flask of the Magisters", "flask_of_the_blood_knights_2": "Flask of the Blood Knights",
          "flask_of_the_shattered_sun_2": "Flask of the Shattered Sun", "flask_of_thalassian_resistance_2": "Flask of Thalassian Resistance"}
# only these lines of a text go to the simulator, which has options that read and write files
KEEP = re.compile(r"^(level|race|role|professions|spec|zandalari_loa|talents|[a-z]+_talents)=([\w/+:=-]*)$")
ITEM = re.compile(r"^(#\s*)?(head|neck|shoulders?|back|chest|wrists?|hands?|waist|legs?|feet|foot|finger[12]|trinket[12]|main_hand|off_hand)=(.*)$")
OPTION = re.compile(r"^(id|bonus_id|enchant_id|gem_id|gem_bonus_id|crafted_stats|crafting_quality|drop_level|content_tuning|redirected_base_stats|ilevel|titan_disc_id)=([\d/]+)$")


# ---- reading what the character has ----

def options(text: str) -> dict[str, str]:
    return {m[1]: m[2] for m in (OPTION.match(p.strip()) for p in text.split(",")) if m}


def parse(text: str) -> dict:
    """The text of /simc: {class, name, base: [lines], worn: {slot: item}, bags, vault, loadouts}."""
    out = {"class": "", "name": "", "base": [], "worn": {}, "bags": [], "vault": [], "loadouts": []}
    place, name, loadout = "bags", "", ""
    for line in text.replace("\r", "").split("\n"):
        line = line.strip()
        if line.startswith("###"):
            place = "vault" if re.match(r"### Weekly", line) else "bags"
            continue
        m = ITEM.match(line)
        if m:
            o = options(m[3])
            if o.get("id"):
                level = re.search(r"^(.*) \((\d+)\)$", name)
                item = {"slot": SAME.get(m[2], m[2]), "id": int(o["id"]), "opts": o, "name": level[1] if level else name, "ilvl": int(level[2]) if level else 0}
                if m[1]:
                    out[place].append({**item, "where": place})
                else:
                    out["worn"][item["slot"]] = {**item, "where": "worn"}
            name = ""
            continue
        m = re.match(r"# talents=([\w/+=]+)$", line)
        if m:
            out["loadouts"].append({"name": loadout or f"Loadout {len(out['loadouts']) + 1}", "code": m[1], "from": "game"})
            loadout = ""
        elif line.startswith("# Saved Loadout:"):
            loadout = line.split(":", 1)[1].strip()
        elif line.startswith("# "):
            name = line[2:]
        elif m := re.match(r'(\w+)="(.*)"$', line):
            out["class"], out["name"] = m[1].replace("deathknight", "death_knight").replace("demonhunter", "demon_hunter"), m[2]
        elif KEEP.match(line):
            out["base"].append(line)
    return out


def exports(lua: str) -> dict[str, dict]:
    """BArch Export's saved variables: {"Realm/Name/specid": {at, text, bank}}."""
    def string(s: str) -> str:
        return re.sub(r"\\(n|.|\n)", lambda m: "\n" if m[1] == "n" else m[1], s, flags=re.S)
    out = {}
    for m in re.finditer(r'\["([^"\n]+/[^"\n]+/\d+)"\]\s*=\s*\{(.*?)\n\},?', lua, re.S):
        fields = {k: string(v) for k, v in re.findall(r'\["(text|bank|stats)"\]\s*=\s*"((?:[^"\\]|\\.)*)"', m[2], re.S)}
        at = re.search(r'\["at"\]\s*=\s*(\d+)', m[2])
        if fields.get("text") and at:
            out[m[1]] = {"at": int(at[1]), **fields}
    return out


def with_bank(got: dict, bank: dict) -> dict:
    """What was in the bank the last time it was open and is not in the bags or worn now."""
    have = {key(i) for i in [*got["worn"].values(), *got["bags"]]}
    got["bags"] += [{**i, "where": "bank"} for i in bank["bags"] if key(i) not in have and i["id"] not in {h[0] for h in have}]
    return got


def from_items(cls: str, spec: str, race: str, items: list[dict], loadouts: list[dict], level: int = 90) -> dict:
    """The same out of the numbers of the combat log or the character page: what is worn, nothing in the bags."""
    worn = {}
    for i in items:
        o = {"id": str(i["id"])}
        for k, v in (("bonus_id", i.get("bonus")), ("gem_id", i.get("gems"))):
            if v:
                o[k] = "/".join(map(str, v))
        if i.get("enchant"):
            o["enchant_id"] = str(i["enchant"])
        slot = SLOT[i["slot"]]
        worn[slot] = {"slot": slot, "id": i["id"], "opts": o, "name": i.get("name", ""), "ilvl": i["ilvl"], "where": "worn"}
    active = next((l for l in loadouts if l.get("active")), loadouts[0] if loadouts else None)
    return {"class": cls.replace("-", "_"), "name": "", "worn": worn, "bags": [], "vault": [], "loadouts": [{**l, "from": "game"} for l in loadouts if l is not active],
            "base": [f"level={level}", f"race={re.sub(r'[^a-z]+', '_', race.lower())}", f"spec={spec.replace('-', '_')}"] + ([f"talents={active['code']}"] if active else [])}


def out_of_pvp(got: dict, pve: dict | None) -> bool:
    """The text was written in PvP gear, and the simulator only fights bosses: the last PvE set seen takes its place as what is
    worn, and the PvP pieces go to the bags. False when nothing was changed."""
    if armory.kind_of(list(got["worn"].values())) != "pvp" or not pve:
        return False
    owned = [*got["worn"].values(), *got["bags"]]
    worn = {}
    for slot, i in pve["worn"].items():
        same = [o for o in owned if o["id"] == i["id"] and not any(o is w for w in worn.values())]
        bonus = set(i["opts"].get("bonus_id", "").split("/"))
        # the piece as it is now (upgraded since, another gem); sold or in the bank: as it was seen
        worn[slot] = max(same, key=lambda o: len(bonus & set(o["opts"].get("bonus_id", "").split("/"))), default=i)
    used = [id(w) for w in worn.values()]
    got["bags"] = [{**o, "where": "bags"} for o in owned if id(o) not in used]
    got["worn"] = {slot: {**i, "slot": slot, "where": "worn"} for slot, i in worn.items()}
    return True


ALPHABET = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/"


def build(code: str) -> str:
    """What a talent code chooses, without its header (version, spec and the tree's hash, which not every site fills in)."""
    return "".join(format(ALPHABET.index(c), "06b")[::-1] for c in code if c in ALPHABET)[152:].rstrip("0")


def talent_lines(traits: list, data: str) -> list[str]:
    """The log's talents [[entry, rank]] as the simulator takes them; data is its own list of every talent."""
    tree = {int(e): int(t) for t, e in re.findall(r"^\s*\{\s*(\d+),\s*\d+,\s*(\d+),", data, re.M)}
    out = {n: "/".join(f"{e}:{r}" for e, r in traits if tree.get(e) == n) for n in (1, 2, 3)}
    return [f"{name}_talents={out[n]}" for n, name in ((1, "class"), (2, "spec"), (3, "hero")) if out[n]]


def key(i: dict) -> tuple:
    return i["id"], i["opts"].get("bonus_id", ""), i["opts"].get("crafted_stats", ""), i["opts"].get("ilevel", "")


def kind(slot: str) -> str:
    return re.sub(r"\d$", "", slot)


def read_use(d: dict) -> dict:
    """What a Wowhead tooltip says about who can wear an item and how."""
    t = d.get("tooltip", "")
    armor, weapon = re.search(r"<!--scstart4:(-?\d+)-->", t), re.search(r"<td>([\w -]+)</td><th><!--scstart2:(\d+)-->", t)
    level = re.search(r"<!--ilvl-->(\d+)", t)
    return {"armor": int(armor[1]) if armor else 0, "hand": weapon[1] if weapon else "", "main": [int(x) for x in re.findall(r"<!--stat(\d+)-->", t) if x != "7"],
            "sockets": len(re.findall(r">\s*Prismatic Socket\s*<", t)), "embellished": "Embellished" in t, "unique": "Unique-Equipped" in t,
            "classes": [armory.slug(armory.flat(c)) for c in re.findall(r'href="/class=[^>]*>(.*?)</a>', t)], "ilvl": int(level[1]) if level else 0,
            "icon": armory.icon(d.get("icon", "")), "name": armory.html.unescape(d.get("name", "")), "quality": d.get("quality", 1)}


def usable(i: dict, use: dict, cls: str, spec: str, worn: dict) -> bool:
    main = MAIN["int" if WEARS[cls] == 1 or (cls, spec) in INTELLECT or cls == "evoker" else "str" if cls in STRENGTH else "agi"]
    if use["classes"] and cls not in use["classes"]:
        return False
    if i["slot"] in ("main_hand", "off_hand"):
        mine = worn.get(i["slot"])
        if not mine or use["hand"] != mine.get("use", {}).get("hand"):            # keeps the kind of weapon in hand
            return False
    elif 1 <= use["armor"] <= 4 and i["slot"] != "back" and use["armor"] != WEARS[cls]:
        return False
    return not use["main"] or bool(set(use["main"]) & main)


def candidates(got: dict, cls: str, spec: str) -> tuple[dict[str, list[dict]], int]:
    """{kind of slot: [items]}, the worn ones first, and how many others were left out. Every item has its `use`."""
    pools: dict[str, list[dict]] = {}
    for slot, i in got["worn"].items():
        pools.setdefault(kind(slot), []).append(i)
    out = 0
    for i in got["bags"] + got["vault"]:
        pool = pools.get(kind(i["slot"]))
        if not pool or any(key(i) == key(p) and i["where"] != "vault" for p in pool):
            continue
        if i["ilvl"] < min(p["ilvl"] for p in pool if p["where"] == "worn") - TOO_LOW or not usable(i, i["use"], cls, spec, got["worn"]):
            out += 1
            continue
        pool.append(i)
    return pools, out


# ---- the sets ----

def dressed(gear: dict[str, dict], worn: dict[str, dict], unique: set[str]) -> dict[str, dict] | None:
    """A set as it would be worn: missing enchantments and gems filled in, the one unique gem kept; None when not allowed."""
    ids = [i["id"] for s, i in gear.items() if kind(s) in PAIRS or s in ("main_hand", "off_hand")]
    pairs = [[gear[s]["id"] for s in p if s in gear] for p in PAIRS.values()]
    if any(len(p) != len(set(p)) for p in pairs) or sum(1 for i in gear.values() if i["use"]["embellished"]) > 2 or not ids:
        return None
    worn_gems = [g for i in worn.values() for g in i["opts"].get("gem_id", "").split("/") if g and g != "0"]
    plain = [g for g in worn_gems if g not in unique]
    filler = max(set(plain), key=plain.count) if plain else ""
    special = next((g for g in worn_gems if g in unique), "")
    out, there, room = {}, False, []
    for slot, i in gear.items():
        o = dict(i["opts"])
        if "enchant_id" not in o:
            mine = next((worn[s]["opts"]["enchant_id"] for s in ([slot] if slot in worn else []) + [s for s in worn if kind(s) == kind(slot)]
                         if "enchant_id" in worn[s]["opts"]), "")
            if mine:
                o["enchant_id"] = mine
        gems = [g for g in o.get("gem_id", "").split("/") if g and g != "0"]
        if special in gems:
            if there:                                          # two pieces that carry it: one gives it up
                gems = [filler if g == special else g for g in gems if g != special or filler]
            there = True
        if i["where"] != "worn" and not gems and i["use"]["sockets"] and filler:
            gems = [filler] * i["use"]["sockets"]
        if any(g not in unique for g in gems):
            room.append((i["where"] == "worn", slot))
        if gems:
            o["gem_id"] = "/".join(gems)
        out[slot] = {**i, "opts": o}
    if special and not there and room:
        slot = min(room)[1]
        gems = out[slot]["opts"]["gem_id"].split("/")
        gems[next(n for n, g in enumerate(gems) if g not in unique)] = special
        out[slot]["opts"]["gem_id"] = "/".join(gems)
    return out


def choices(pools: dict[str, list[dict]]) -> dict[str, list[dict[str, dict]]]:
    """For each kind of slot, the ways to fill it: {"finger": [{finger1: a, finger2: b}, ...]}."""
    out = {}
    for k, pool in pools.items():
        pool = [i for i in pool if i["where"] != "vault"]
        if k in PAIRS and len(pool) > 1:
            out[k] = [dict(zip(PAIRS[k], p)) for p in itertools.combinations(pool, 2) if p[0]["id"] != p[1]["id"]]
        else:
            out[k] = [{PAIRS[k][0] if k in PAIRS else k: i} for i in pool]
    return out


def count(ways: dict) -> int:
    return math.prod(len(w) for w in ways.values())


def narrowed(ways: dict, loss: dict, most: int = MOST) -> dict:
    """Fewer than `most` sets, giving up first the way that loses the most by itself. loss: {(kind, index): %}."""
    left = {k: list(enumerate(w)) for k, w in ways.items()}
    while math.prod(len(w) for w in left.values()) > most:
        k, n = max(((k, n) for k, w in left.items() if len(w) > 1 for n, _ in w if n), key=lambda x: loss.get(x, 0), default=(None, 0))
        if k is None:
            break
        left[k] = [(m, w) for m, w in left[k] if m != n]
    return {k: [w for _, w in v] for k, v in left.items()}


def sets(ways: dict, worn: dict, unique: set[str], worth: dict[int, float] | None = None) -> list[dict]:
    """Every set that is allowed; with the worth of each way by itself ({id(way): %}), the best guesses first."""
    out = []
    if worth:
        ways = {k: sorted(w, key=lambda part: -worth.get(id(part), 0)) for k, w in ways.items()}
    for pick in itertools.product(*ways.values()):
        got = dressed({s: i for part in pick for s, i in part.items()}, worn, unique)
        if got:
            out.append((sum(worth.get(id(part), 0) for part in pick) if worth else 0, got))
    return [g for _, g in sorted(out, key=lambda x: -x[0])]


def item_line(slot: str, i: dict) -> str:
    return f"{slot}=," + ",".join(f"{k}={v}" for k, v in i["opts"].items())


def tip_of(i: dict) -> dict:
    """What a tooltip needs to show this very piece."""
    many = lambda k: [int(x) for x in i["opts"].get(k, "").split("/") if x and x != "0"]                           # noqa: E731
    return {"id": i["id"], "bonus": many("bonus_id"), "ench": int(i["opts"].get("enchant_id", "0").split("/")[0]), "gems": many("gem_id"), "ilvl": i["ilvl"]}


def changes(gear: dict, worn: dict) -> list[dict]:
    """What to put on and in place of what: a ring that only moved to the other hand is no change."""
    out = []
    for k in dict.fromkeys(kind(s) for s in gear):
        on, was = [i for s, i in gear.items() if kind(s) == k], [i for s, i in worn.items() if kind(s) == k]
        new = [i for i in on if key(i) not in [key(w) for w in was]]
        old = [w for w in was if key(w) not in [key(i) for i in on]]
        for i, w in itertools.zip_longest(new, old):
            if i:
                slot = next((s for s in worn if w and worn[s] is w), k)
                out.append({"slot": LABEL.get(slot, k), "name": i["name"], "ilvl": i["ilvl"], "icon": i["use"]["icon"], "quality": i["use"]["quality"],
                            "where": i["where"], "tip": tip_of(i), "old": tip_of(w) if w else None, "instead": w["name"] if w else "", "instead_ilvl": w["ilvl"] if w else 0})
    return out


def profile(got: dict, extra: list[str]) -> list[str]:
    worn = [item_line(s, i) for s, i in got["worn"].items()]
    return [f'{got["class"].replace("_", "")}="me"', *got["base"], "position=back", *extra, *worn]


# ---- running ----

def spare_cores() -> set[int] | None:
    """While the game runs: the cores away from its big cache (an X3D's other half). None: all of them."""
    if sys.platform != "linux":
        return None
    try:
        playing = any(b"WoW.exe" in p.read_bytes() for p in Path("/proc").glob("[0-9]*/cmdline") if p.is_file())
    except OSError:
        playing = True
    if not playing:
        return None
    caches: dict[int, set[int]] = {}
    for c in Path("/sys/devices/system/cpu").glob("cpu[0-9]*/cache/index3/size"):
        caches.setdefault(int(re.sub(r"\D", "", c.read_text())), set()).add(int(re.sub(r"\D", "", c.parts[5])))
    if len(caches) > 1:
        return caches[min(caches)]
    every = sorted(os.sched_getaffinity(0))
    return set(every[len(every) // 2:])


class Simulator:
    def __init__(self):
        self.exe = wow_simc.binary()
        if not self.exe.exists():
            raise ValueError("SimulationCraft is not built: barch armory simc")
        self.cores = spare_cores()
        self.threads = len(self.cores) if self.cores else max(1, (os.cpu_count() or 2) - 2)
        self.ran = 0

    def __call__(self, lines: list[str], error: float, more: dict[str, list[str]] | None = None) -> dict:
        """The simulator's own report. more: {name: the lines it changes} are simulated in the same run."""
        with tempfile.TemporaryDirectory(prefix="barch-sim-") as folder:
            told, asked = Path(folder, "out.json"), Path(folder, "in.simc")
            text = lines + ([f"target_error={error}"] if error else []) + (["analyze_error_interval=20"] if error > 1 else []) + [f"threads={self.threads}", f"json2={told.as_posix()}"]
            if more:
                text += [f"profileset_work_threads={max(1, self.threads // len(more))}"]
                text += [f'profileset."{n}"+={l}' for n, ls in more.items() for l in ls]
            asked.write_text("\n".join(text) + "\n", encoding="utf-8")
            how = {"creationflags": 0x4000 | 0x08000000} if sys.platform == "win32" else {"preexec_fn": self.quietly}        # below normal, no console
            r = subprocess.run([str(self.exe), str(asked)], capture_output=True, text=True, encoding="utf-8", errors="replace", cwd=folder, check=False, **how)
            self.ran += 1 + len(more or {})
            if not told.exists():
                why = [l for l in (r.stderr + r.stdout).split("\n") if "rror" in l or "Unknown option" in l]
                raise ValueError("SimulationCraft: " + (why[0].strip()[:300] if why else f"exit {r.returncode}"))
            return json.loads(told.read_text(encoding="utf-8"))["sim"]

    def code(self, lines: list[str]) -> str:
        """The talent code of a profile that spells its talents out."""
        with tempfile.TemporaryDirectory(prefix="barch-sim-") as folder:
            Path(folder, "in.simc").write_text("\n".join([*lines, "iterations=50", f"save={Path(folder, 'out.simc').as_posix()}"]) + "\n", encoding="utf-8")
            subprocess.run([str(self.exe), "in.simc"], capture_output=True, cwd=folder, check=False)
            m = re.search(r"^talents=([\w/+=]+)$", Path(folder, "out.simc").read_text(encoding="utf-8"), re.M)
            return m[1] if m else ""

    def quietly(self):
        os.nice(19)
        if self.cores:
            os.sched_setaffinity(0, self.cores)


def damage(sim: dict) -> tuple[float, dict[str, float]]:
    return sim["players"][0]["collected_data"]["dps"]["mean"], {r["name"]: r["mean"] for r in (sim.get("profilesets") or {}).get("results", [])}


def simplest(options: list[tuple[float, int, object]], same: float = CLOSE):
    """Of [(damage, changes, what)], the one with fewest changes among those as good as the best."""
    top = max(o[0] for o in options)
    return min((o for o in options if o[0] >= top * (1 - same / 100)), key=lambda o: (o[1], -o[0]))


def pct(new: float, old: float) -> float:
    return round(100 * (new / old - 1), 2)


def one_fight(simulate, got: dict, pools: dict, unique: set, fight: tuple, extra: list[str], loadouts: list[dict], tell) -> dict:
    ident, group, title, opts = fight
    worn, rough = got["worn"], NOISY.get(ident, 1)
    fine = FINE * rough
    now = next((l.split("=", 1)[1] for l in got["base"] if l.startswith("talents=")), "")
    lines = profile(got, extra) + opts
    # the loadouts, in what is worn
    others = [l for l in loadouts if l["code"] != now and group in l.get("for", (group,))]
    tell(f"{title}: talents")
    base, by = damage(simulate(lines, fine * 2, {f"t{n}": [f"talents={l['code']}"] for n, l in enumerate(others)}))
    ranked = sorted([{"name": "The one in use", "code": now, "from": "game", "dps": base}] + [{**l, "dps": by[f"t{n}"]} for n, l in enumerate(others) if f"t{n}" in by], key=lambda l: -l["dps"])
    talk = [f"talents={ranked[0]['code']}"] if ranked[0]["code"] != now else []
    # each way to fill a slot by itself, then the whole sets
    ways = choices(pools)
    alone = {}
    for k, w in ways.items():
        w.sort(key=lambda part: not all(i["where"] == "worn" for i in part.values()))          # the worn one is index 0
        for n, part in enumerate(w[1:], 1):
            gear = dressed({**{s: i for s, i in worn.items() if kind(s) != k}, **part}, worn, unique)
            if gear:
                alone[(k, n)] = gear
    vault = {("vault", n): gear for n, i in enumerate(i for p in pools.values() for i in p if i["where"] == "vault")
             for s in [i["slot"]] if (gear := dressed({**worn, s: i}, worn, unique))}
    single, possible, tried = {}, count(ways), 0
    lift = lambda gear: talk + [item_line(s, i) for s, i in gear.items() if s not in worn or i["opts"] != worn[s]["opts"]]          # noqa: E731
    if alone or vault:
        tell(f"{title}: {len(alone) + len(vault)} pieces, one by one")
        ref, by = damage(simulate(lines + talk, 0.3 * rough, {f"{k}:{n}": lift(g) for (k, n), g in (alone | vault).items()}))
        single = {x: pct(by[f"{x[0]}:{x[1]}"], ref) for x in alone | vault if f"{x[0]}:{x[1]}" in by}
    best = [worn]
    if alone:
        loss = {x: -v for x, v in single.items()}
        every = sets(narrowed(ways, loss), worn, unique, {id(ways[k][n]): v for (k, n), v in single.items() if k != "vault"})
        tried = len(every)
        tell(f"{title}: {tried} sets")
        best = every
        for error, go_on in SIEVE:
            if len(best) > go_on:
                _, by = damage(simulate(lines + talk, error * rough, {f"s{n}": lift(g) or ["position=back"] for n, g in enumerate(best)}))
                order = [int(n[1:]) for n, _ in sorted(by.items(), key=lambda x: -x[1])[:go_on]]
                best = [best[n] for n in dict.fromkeys(order + (list(range(min(GUESSES, len(every)))) if best is every else []))]
    # the best ones again, and what is worn, with the two best loadouts
    if worn not in best:
        best = [*best, worn]
    tell(f"{title}: the best again")
    last = {f"f{n}_{m}": [f"talents={l['code']}"] + [x for x in lift(g) if not x.startswith("talents=")] for n, g in enumerate(best) for m, l in enumerate(ranked[:2])}
    base, by = damage(simulate(lines, fine, last))
    mine = next(l for l in ranked if l["code"] == now)
    options = [(base, 0, (worn, mine))]
    for name, dps in by.items():
        n, m = map(int, name[1:].split("_"))
        options.append((dps, len(changes(best[n], worn)) + (ranked[m]["code"] != now), (best[n], ranked[m])))
    dps, _, (gear, build) = simplest(options)
    # pieces that came along without bringing anything stay off
    slots = [k for k in dict.fromkeys(kind(s) for s in gear) if changes({s: i for s, i in gear.items() if kind(s) == k}, {s: i for s, i in worn.items() if kind(s) == k})]
    back = lambda kinds: dressed({**{s: i for s, i in gear.items() if kind(s) not in kinds}, **{s: i for s, i in worn.items() if kind(s) in kinds}}, worn, unique)      # noqa: E731
    without = {k: g for k in slots if (g := back([k]))}
    if len(without) > 1:
        code = [f"talents={build['code']}"]
        wear = lambda g: code + [item_line(s, i) for s, i in g.items()]                                            # noqa: E731
        ref, by = damage(simulate(lines + wear(gear), fine, {f"w{n}": wear(g) for n, g in enumerate(without.values())}))
        idle = [k for n, k in enumerate(without) if pct(ref, by.get(f"w{n}", 0) or ref) < IDLE]
        lean = back(idle) if idle else None
        if lean:
            _, by = damage(simulate(lines, fine, {"lean": wear(lean)}))
            if by["lean"] >= dps * (1 - CLOSE / 100):
                gear, dps = lean, by["lean"]
    final = profile({**got, "worn": gear, "base": [l for l in got["base"] if not l.startswith("talents=")] + [f"talents={build['code']}"]}, extra) + opts
    # what to drink, and what a point of each stat is worth now and in that set
    tell(f"{title}: consumables and stats")
    drinks = {"potion": POTIONS, "flask": FLASKS}
    _, by = damage(simulate(final, fine * 1.5, {f"{k}:{o}": [f"{k}={o}"] for k, os_ in drinks.items() for o in os_}))
    drink = {k: sorted(({"name": name, "dps": by[f"{k}:{o}"]} for o, name in os_.items() if f"{k}:{o}" in by), key=lambda d: -d["dps"]) for k, os_ in drinks.items()}
    scale = ["calculate_scale_factors=1", "scale_only=" + ",".join(("crit_rating", "haste_rating", "mastery_rating", "versatility_rating"))]
    weights = simulate(lines + scale + [f"iterations={round(TURNS / NOISY.get(ident, 1))}"], 0)["players"][0].get("scale_factors") or {}
    names = [i for p in pools.values() for i in p if i["where"] == "vault"]
    ones = []
    for (k, n), gain in single.items():
        if k == "vault":
            i = names[n]
            ones.append({"slot": LABEL.get(i["slot"], k), "name": i["name"], "ilvl": i["ilvl"], "icon": i["use"]["icon"], "quality": i["use"]["quality"], "where": "vault", "tip": tip_of(i), "gain": gain, "instead": worn[i["slot"]]["name"]})
        elif len(diff := changes(alone[(k, n)], worn)) == 1:
            ones.append({**diff[0], "gain": gain})
    seen = {}
    for o in sorted(ones, key=lambda o: -o["gain"]):           # a ring's better place only
        seen.setdefault((o["name"], o["ilvl"]), o)
    return {"id": ident, "group": group, "name": title, "worn": round(base), "best": round(dps), "gain": pct(dps, base), "error": round(fine, 2), "changes": changes(gear, worn),
            "talents": {**{k: build[k] for k in ("name", "code", "from")}, "change": build["code"] != now},
            "loadouts": [{"name": l["name"], "from": l["from"], "code": l["code"], "gain": pct(l["dps"], next(x for x in ranked if x["code"] == now)["dps"])} for l in ranked],
            "singles": list(seen.values()), "weights": {name: round(weights.get(k, 0), 1) for k, name in STATS.items()},
            "drink": {k: [{"name": d["name"], "loss": pct(d["dps"], v[0]["dps"])} for d in v] for k, v in drink.items() if v},
            "possible": possible, "simulated": tried, "_gear": gear, "_talents": build}


def all_round(simulate, got: dict, extra: list[str], fights: list[dict]) -> dict:
    """The set that loses least over the fights of a group, for one who does not change gear at each pull."""
    now = next((l.split("=", 1)[1] for l in got["base"] if l.startswith("talents=")), "")
    ways = {"worn": {"_gear": got["worn"], "_talents": {"name": "The one in use", "code": now, "from": "game"}}}
    for f in fights:
        ways.setdefault(json.dumps([[s, i["opts"]] for s, i in f["_gear"].items()] + [f["_talents"]["code"]]), f)
    out = {}
    for group in dict.fromkeys(f["group"] for f in fights):
        inside = [f for f in fights if f["group"] == group]
        if len(inside) < 2:
            continue
        total = dict.fromkeys(ways, 0.0)
        for f in inside:
            opts = next(x[3] for x in FIGHTS if x[0] == f["id"])
            _, by = damage(simulate(profile(got, extra) + opts, FINE * 1.5 * NOISY.get(f["id"], 1), {str(n): [f"talents={w['_talents']['code']}"] + [item_line(s, i) for s, i in w["_gear"].items()] for n, w in enumerate(ways.values())}))
            for n, w in enumerate(ways):
                total[w] += pct(by[str(n)], f["worn"]) / len(inside)
        w = simplest([(100 + v, len(changes(ways[k]["_gear"], got["worn"])) + (ways[k]["_talents"]["code"] != now), k) for k, v in total.items()])[2]
        out[group] = {"gain": round(total[w], 2), "changes": changes(ways[w]["_gear"], got["worn"]),
                      "talents": {**{k: ways[w]["_talents"][k] for k in ("name", "code", "from")}, "change": ways[w]["_talents"]["code"] != now}}
    return out


# ---- what to simulate ----

def game_sets(who: str) -> list[dict]:
    """What BArch Export saw the character wear, a set for each spec, as wow_armory.sheet wants them (names still to come)."""
    realm, name = who.split("/")
    places, out = {v: k for k, v in SLOT.items()}, []
    numbers = lambda text: [int(x) for x in (text or "").split("/") if x.isdigit() and x != "0"]                     # noqa: E731
    for f in Path(armory.GAME).glob(SAVED):
        for k, e in exports(f.read_text(encoding="utf-8", errors="replace")).items():
            r, n, s = k.split("/")
            if armory.slug(r) != realm or n.lower() != name or int(s) not in armory.SPECS:
                continue
            items = [{"slot": places[slot], "id": i["id"], "ilvl": i["ilvl"], "enchant": int(i["opts"].get("enchant_id") or 0), "bonus": numbers(i["opts"].get("bonus_id")),
                      "gems": numbers(i["opts"].get("gem_id")), "empty": 0} for slot, i in parse(e["text"])["worn"].items() if slot in places]
            ratings = numbers_all(e.get("stats", ""))
            out.append({"spec": armory.SPECS[int(s)][1], "class": armory.SPECS[int(s)][0], "at": e["at"], "from": "game", "items": items,
                        "stats": dict(zip(armory.STATS, ratings)) if len(ratings) == 4 else {}})
    return out


def numbers_all(text: str) -> list[int]:
    return [round(float(x)) for x in text.split("/") if re.fullmatch(r"\d+(\.\d+)?", x)]


def exported(who: str, spec_id: int) -> dict | None:
    """The newest BArch Export of a character and spec."""
    realm, name = who.split("/")
    best = None
    for f in Path(armory.GAME).glob(SAVED):
        for k, e in exports(f.read_text(encoding="utf-8", errors="replace")).items():
            r, n, s = k.split("/")
            if armory.slug(r) == realm and n.lower() == name and int(s) == spec_id and (best is None or e["at"] > best["at"]):
                best = e
    return best


def source(who: str | None, spec: str | None, pasted: str = "") -> dict:
    """{who, spec, class, from, at, got}: the newest of what the game wrote and the last pull, or the pasted text."""
    s = armory.sheet(who, spec, "raid", False)
    who, spec = s["character"]["id"], s["spec"]
    cls = armory.slug(s["character"]["class"])
    if armory.ROLE[(cls, spec)] == "healer":
        raise ValueError("SimulationCraft only simulates damage: there is no simulation for healers; the other tabs work for them")
    at = {"who": who, "spec": spec, "class": cls, "guide": s["guide"], "saved": s["loadouts"]}
    if pasted:
        got = parse(pasted)
        mine = next((l.split("=")[1] for l in got["base"] if l.startswith("spec=")), "")
        if not got["worn"] or not got["class"]:
            raise ValueError("this is not the text of /simc: type /simc in the game, Ctrl+C, and try again")
        if got["class"].replace("_", "-") != cls or mine != spec.replace("-", "_"):
            raise ValueError(f"the text is of a {mine} {got['class']}; choose that character and spec on the left")
        return {**at, "from": "paste", "at": int(time.time()), "got": got}
    number = next(n for n, (c, sp, _) in armory.SPECS.items() if (c, sp) == (cls, spec))
    e = exported(who, number)
    worn = json.loads((armory.STATE / "sets.json").read_text(encoding="utf-8")).get(who, {}).get(f"{spec}/pve")
    if e:
        got = parse(e["text"])
        got = with_bank(got, parse(e["bank"])) if e.get("bank") else got
        swapped = out_of_pvp(got, from_items(cls, spec, s["character"]["race"], worn["items"], []) if worn else None)
        return {**at, "from": "game", "at": e["at"], "got": got, "pve": worn["at"] if swapped else 0, "traits": worn.get("talents") if swapped else None}
    if not worn:
        raise ValueError("nothing to simulate yet: do a pull with /combatlog, or paste the text of /simc")
    return {**at, "from": worn["from"], "at": worn["at"], "traits": worn.get("talents"),
            "got": from_items(cls, spec, s["character"]["race"], worn["items"], s["loadouts"], s["character"]["level"])}


def summary(src: dict) -> dict:
    got = src["got"]
    return {"from": src["from"], "at": src["at"], "pve": src.get("pve", 0), "worn": len(got["worn"]), "bags": len(got["bags"]), "vault": len(got["vault"]), "loadouts": len(got["loadouts"]) + 1}


def kept(who: str, spec: str) -> Path:
    return armory.STATE / f"sim-{who.replace('/', '-')}-{spec}.json"


def run(who: str | None, spec: str | None, pasted: str, only: list[str], say) -> dict:
    began = time.time()
    say(0, 1, "reading the character")
    src = source(who, spec, pasted)
    got = src["got"]
    simulate = Simulator()
    everything = [*got["worn"].values(), *got["bags"], *got["vault"]]
    gems = {g for i in everything for g in i["opts"].get("gem_id", "").split("/") if g and g != "0"}
    with armory.concurrent.futures.ThreadPoolExecutor(12) as pool:
        def tip(i):
            o = i["opts"]
            ask = [f"bonus={o['bonus_id'].replace('/', ':')}"] if o.get("bonus_id") else []
            ask += [f"ilvl={i['ilvl']}"] if i["ilvl"] else []
            return armory.quiet(armory.fetch, f"https://nether.wowhead.com/tooltip/item/{i['id']}" + ("?" + "&".join(ask) if ask else ""), 30 * 24 * armory.HOUR, default="{}")
        for i, t in zip(everything, pool.map(tip, everything)):
            i["use"] = read_use(json.loads(t))
            i["name"], i["ilvl"] = i["name"] or i["use"]["name"] or f"item {i['id']}", i["ilvl"] or i["use"]["ilvl"]
        about = dict(zip(gems, pool.map(lambda g: armory.quiet(armory.fetch, f"https://nether.wowhead.com/tooltip/item/{g}", 30 * 24 * armory.HOUR, default="{}"), gems)))
    unique = {g for g, t in about.items() if "Unique-Equipped" in t}
    pools, left_out = candidates(got, src["class"], src["spec"])
    season = wow_simc.season_profile(src["class"], src["spec"])
    now = next((l.split("=", 1)[1] for l in got["base"] if l.startswith("talents=")), "")
    if src.get("traits"):                                       # the page may have another loadout as the active one
        spelled = talent_lines(src["traits"], (wow_simc.HOME / "src/engine/dbc/generated/trait_data.inc").read_text(encoding="utf-8"))
        rest = [l for l in got["base"] if not l.startswith("talents=")]
        used = simulate.code(profile({**got, "base": rest + spelled}, []))
        if used:
            got["loadouts"] += [{"name": "The active one on the official page", "code": now, "from": "game"}] if now else []
            got["base"], now = [*rest, f"talents={used}"], used
    level = int(next((l.split("=")[1] for l in got["base"] if l.startswith("level=")), 90))
    loadouts = list({build(l["code"]): l for l in
                     [*({**b, "from": "Method", "for": b["for"]} for b in reversed(src["guide"].get("builds") or []) if level >= TOP),
                      *([{"name": "SimulationCraft's raid build", "code": season["talents"], "from": "SimulationCraft"}] if season.get("talents") and level >= TOP else []),
                      *got["loadouts"]] if build(l["code"]) != build(now)}.values())
    fights = [f for f in FIGHTS if not only or f[0] in only]
    parts, done = 5 * len(fights) + 1, 0

    def tell(text):
        nonlocal done
        done += 1
        say(done, parts + 1, text)
    results = [one_fight(simulate, got, pools, unique, f, season.get("lines", []), loadouts, tell) for f in fights]
    tell("one set for everything")
    rounded = all_round(simulate, got, season.get("lines", []), results)
    version = subprocess.run([str(simulate.exe)], capture_output=True, text=True, encoding="utf-8", errors="replace", check=False).stdout.split("\n")[0][:120]
    result = {"ok": True, "character": src["who"], "spec": src["spec"], "at": int(time.time()), "seconds": round(time.time() - began), "simulated": simulate.ran, "left_out": left_out,
              "source": summary(src), "version": version, "fights": [{k: v for k, v in f.items() if not k.startswith("_")} for f in results], "rounded": rounded}
    path = kept(src["who"], src["spec"])
    path.parent.mkdir(parents=True, exist_ok=True)
    tmp = path.with_suffix(".tmp")
    tmp.write_text(json.dumps(result, ensure_ascii=False), encoding="utf-8")
    tmp.replace(path)
    return result


def last(who: str | None, spec: str | None) -> dict:
    told = {"ok": True, "ready": wow_simc.binary().exists(), "paste": str(armory.STATE / "paste.simc")}       # where the app leaves a pasted text
    try:
        src = source(who, spec)
    except ValueError as e:
        return {**told, "source": None, "why": str(e), "result": None}
    try:
        result = json.loads(kept(src["who"], src["spec"]).read_text(encoding="utf-8"))
    except (OSError, ValueError):
        result = None
    return {**told, "source": summary(src), "why": "", "result": result}


def main(argv: list[str]) -> int:
    p = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    p.add_argument("what", choices=("run", "last"))
    p.add_argument("--character")
    p.add_argument("--spec")
    p.add_argument("--paste", action="store_true")
    p.add_argument("--file", default="")
    p.add_argument("--only", default="")
    a = p.parse_args(argv)
    sys.stdout.reconfigure(encoding="utf-8")
    signal.signal(signal.SIGTERM, lambda *_: sys.exit(143))         # stopped from the app: the simulator stops with it
    say = lambda event: print(json.dumps(event, ensure_ascii=False), flush=True)                                  # noqa: E731
    try:
        if a.what == "last":
            say(last(a.character, a.spec))
        else:
            pasted = Path(a.file).read_text(encoding="utf-8")[:400_000] if a.file else sys.stdin.read(400_000) if a.paste else ""
            say({"type": "done", "result": run(a.character, a.spec, pasted, [x for x in a.only.split(",") if x], lambda n, of, text: say({"type": "progress", "done": n, "of": of, "text": text}))})
    except (OSError, ValueError, KeyError) as e:
        error = f"{type(e).__name__}: {e}" if isinstance(e, KeyError) else str(e)
        say({"type": "error", "ok": False, "error": error})
        return 1
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
