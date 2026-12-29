#!/usr/bin/env python3
"""barch armory: my World of Warcraft character against what the best players of the same spec wear, for raid, Mythic+
and PvP, with what to change first (quickshell/armory shows it).

    wow_armory.py sheet [--character realm/name] [--spec slug] [--mode raid|mm|solo|2v2|3v3|blitz] [--fresh]
    wow_armory.py explain [same options]        the sheet told by Claude (kept until the sheet changes)

Where it comes from, none with a key and each kept for a while (--fresh asks for the character again):
  - the official character page: gear, talents, ratings; the game updates it at logout;
  - the BArch Export addon: what I wear, written at /barch (or /reload) and at logout;
  - the combat log: the set worn at the last pull, so the raid set does not wait for a logout;
  - murlok.io: what the top 50 of a spec use in Mythic+ and in each PvP bracket (asked by class and spec only);
  - Warcraft Logs, only with a key (wow_logs.py): what the top 50 raiders wear;
  - method.gg: the raid lists, consumables and what the patch changed; Wowhead's tooltips: an item by its number.
Only the official page is asked by the character's name. parsing and advice are pure (agent/tests/test_wow_armory.py).
"""
from __future__ import annotations

import argparse
import concurrent.futures
import glob
import gzip
import hashlib
import html
import html.parser
import json
import mmap
import os
import re
import shutil
import subprocess
import sys
import time
import unicodedata
import urllib.error
import urllib.parse
import urllib.request
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))       # python3 -I leaves it out
import wow_logs  # noqa: E402
import wow_place  # noqa: E402
import wow_simc  # noqa: E402
from wow_specs import SPECS  # noqa: E402

GAME = wow_place.game_dir()
CACHE = Path(os.environ.get("XDG_CACHE_HOME", Path.home() / ".cache")) / "barch/wow"
STATE = Path(os.environ.get("XDG_STATE_HOME", Path.home() / ".local/state")) / "barch/wow"
MODES = {"raid": "Raid", "mm": "Mythic+", "solo": "Solo Shuffle", "2v2": "2v2", "3v3": "3v3", "blitz": "Blitz"}
PVP = {"solo", "2v2", "3v3", "blitz"}
HOUR = 3600

ROLE = {(c, s): r for c, s, r in SPECS.values()}

# the armory's name of a slot, the log's order, the guides' name
SLOTS = [("head", 0, "Head", "Head"), ("neck", 1, "Neck", "Neck"), ("shoulder", 2, "Shoulders", "Shoulders"),
         ("back", 14, "Back", "Back"), ("chest", 4, "Chest", "Chest"), ("wrist", 8, "Wrist", "Wrist"),
         ("hand", 9, "Hands", "Hands"), ("waist", 5, "Waist", "Waist"), ("leg", 6, "Legs", "Legs"),
         ("foot", 7, "Feet", "Feet"), ("leftFinger", 10, "Rings", "Ring 1"), ("rightFinger", 11, "Rings", "Ring 2"),
         ("leftTrinket", 12, "Trinkets", "Trinket 1"), ("rightTrinket", 13, "Trinkets", "Trinket 2"),
         ("weapon", 15, "Main Hand", "Weapon"), ("offhand", 16, "Off Hand", "Off hand")]
GUIDE_SLOT = {"cloak": "Back", "gloves": "Hands", "belt": "Waist", "boots": "Feet", "ring": "Rings", "ring 1": "Rings",
              "ring 2": "Rings", "rings": "Rings", "trinket": "Trinkets", "trinket 1": "Trinkets", "trinket 2": "Trinkets",
              "weapon": "Main Hand", "main hand": "Main Hand", "main-hand": "Main Hand", "off hand": "Off Hand",
              "off-hand": "Off Hand", "offhand": "Off Hand", "bracers": "Wrist", "bracer": "Wrist", "wrists": "Wrist",
              "shoulder": "Shoulders", "helm": "Head", "helmet": "Head", "weapons": "Main Hand", "leg": "Legs", "pants": "Legs", "amulet": "Neck"}
STATS = ("Critical Strike", "Haste", "Mastery", "Versatility")
WEIGHT = {"Main Hand": 3, "Trinkets": 2}                       # how much a slot matters next to the others
PVP_NAME = re.compile(r"\b(Gladiator|Competitor|Aspirant|Combatant)'s\b")


# ---- text ----

def flat(s: str) -> str:
    """The text of a piece of HTML."""
    s = re.sub(r"<(script|style|svg)\b.*?</\1>", " ", s, flags=re.S)
    return re.sub(r" ([,.;:!?)])(?=\s|$)", r"\1", re.sub(r"\s+", " ", html.unescape(re.sub(r"<[^>]+>", " ", s)))).strip()


def bare(name: str) -> str:
    """An enchantment by the same name wherever it comes from."""
    name = re.sub(r"\|A:.*?\|a", "", name).replace("’", "'")
    name = re.sub(r"^\s*Enchanted:\s*", "", name)
    return re.sub(r"^\s*Enchant [\w ]+? - ", "", name).strip().lower()


def slug(name: str) -> str:
    name = unicodedata.normalize("NFC", name).lower().replace("'", "").replace("’", "")
    return re.sub(r"\s+", "-", name.strip())


def where_from(text: str) -> str:
    return text.replace("’", "'")


def icon(name: str) -> str:
    return f"https://wow.zamimg.com/images/wow/icons/large/{name.lower()}.jpg" if name else ""


# ---- reading each source ----

def read_page(page: str) -> dict:
    """The character out of the official page."""
    m = re.search(r"characterProfileInitialState\s*=\s*", page)
    if not m:
        raise ValueError("the character page changed, or there is no such character")
    return json.JSONDecoder().raw_decode(page, m.end())[0]


def read_tooltip(d: dict) -> dict:
    """What matters of a Wowhead tooltip of a worn item."""
    t = d.get("tooltip", "")
    one = lambda p: (re.search(p, t, re.S) or [None, ""])[1]                       # noqa: E731
    track = re.search(r"Upgrade Level: ([\w ]+?) <!--uindex-->(\d+)/(\d+)", t)
    drop = re.search(r"Dropped by: (.*?)<", t)
    return {"name": html.unescape(d.get("name", "")), "icon": icon(d.get("icon", "")), "quality": d.get("quality", 1),
            "ilvl": int(one(r"<!--ilvl-->(\d+)") or 0), "enchant": flat(one(r"<!--ee[\d:]+-->(.*?)</span>")),
            "track": [track[1], int(track[2]), int(track[3])] if track else None,
            "set": html.unescape(one(r'href="/item-set=[^"]*"[^>]*>([^<]+)<')), "source": flat(drop[1]) if drop else "",
            "empty": len(re.findall(r">\s*Prismatic Socket\s*<", t)), "use": flat(one(r"<!--useText:0:1-->(.*?)<!--useText:1-->")),
            "stats": {n: int(v.replace(",", "")) for v, n in re.findall(r"<!--rtg\d+-->([\d,]+) ([A-Z][A-Za-z ]+?)<", t) if n in STATS}}


def read_murlok(page: str) -> dict:
    """Top 50: {slots: {Head: [{name, id, icon, count, tag}]}, enchants, gems, embellishments, stats, talents, hero, races}.
    The page names its pieces without their numbers: id is 0 until identify() finds it."""
    def part(ident: str) -> str:
        """The section with this id, up to the next of them."""
        m = re.search(r'<section [^>]*id="%s"' % ident, page)
        if not m:
            return ""
        end = re.search(r'<section [^>]*id="(?:stats|talents|gear|embellishments|enchantments|gems|races)"', page[m.end():])
        return page[m.end():m.end() + end.start() if end else None]

    def cards(text: str) -> list[dict]:
        out = []
        for li in re.split(r'<li class="vi-poppable', text)[1:]:
            name = re.search(r"<h[34][^>]*>(.*?)</h[34]>", li, re.S)
            tags = [flat(x) for x in re.findall(r'<li class="vi-media-object[^>]*>(.*?)</li>', li, re.S)]
            counts = [int(x) for x in tags if x.isdigit()]
            if not name or not counts:
                continue
            img = re.search(r'<img [^>]*src="([^"]+)"', li)
            out.append({"name": flat(name[1]), "id": 0, "icon": img[1] if img else "",
                        "count": counts[-1], "tag": next((x for x in tags if x and not x.isdigit()), "")})
        return out

    def grouped(text: str) -> dict:
        bits = re.split(r"<h3[^>]*>(.*?)</h3>", text, flags=re.S)
        return {flat(k): cards(v) for k, v in zip(bits[1::2], bits[2::2]) if cards(v)}

    stats, order = {}, []
    secondary = re.search(r"Secondary Stats\s*</h3>(.*?)</section>", part("stats"), re.S)
    if secondary:
        for pct, rating, name in re.findall(r"<dd>\+(\d+)%</dd>\s*<dd[^>]*>\+([\d,]+)</dd>\s*<dt[^>]*>([^<]+)</dt>", secondary[1]):
            stats[flat(name)] = {"pct": int(pct), "rating": int(rating.replace(",", ""))}
        listed = re.search(r"<ol>(.*?)</ol>", secondary[1], re.S)
        order = [flat(x) for x in re.findall(r"<li[^>]*>(.*?)</li>", listed[1])] if listed else []
    talents = {}
    build = part("talents")
    marks = [(m.start(), flat(m[1]), "talent-tree-hero" in m[0]) for m in
             re.finditer(r'<div class="vi-box talent-tree-[a-z]+ [^"]*"[^>]*>\s*<h3[^>]*>(.*?)</h3>', build, re.S)]
    for (at, title, is_hero), (end, *_) in zip(marks, marks[1:] + [(len(build), "", False)]):
        found = re.findall(r'<img alt="([^"]+)"[^>]*src="([^"]+)"[^>]*>\s*<p>(\d+)</p>', build[at:end])
        if found:
            talents[title + (" Hero Talents" if is_hero else " Talents")] = [{"name": html.unescape(n), "icon": i, "count": int(c)} for n, i, c in found]
    hero = {k.replace(" Hero Talents", ""): max(x["count"] for x in v) for k, v in talents.items() if k.endswith("Hero Talents")}
    head = page[max(page.find("<h1"), 0):]
    text = flat(head[:head.find('id="stats"') + 1])
    return {"slots": grouped(part("gear")), "enchants": grouped(part("enchantments")), "gems": grouped(part("gems")),
            "embellishments": cards(part("embellishments")), "races": cards(part("races"))[:4],
            "stats": {k: v for k, v in stats.items() if k in STATS}, "order": order,
            "talents": talents, "hero": hero, "updated": (re.search(r"Updated ([\w ]+? ago)", text) or ["", ""])[1],
            "rating": (re.search(r"From (\d+ to \d+)", text) or ["", ""])[1]}


def read_abilities(page: str) -> dict[str, dict]:
    """What each talent of a spec does, out of the boxes of its page: {name: {icon, how, text}}."""
    out = {}
    for box in re.split(r'<div class="vi-box popup-panel ', page)[1:]:
        box = box.split('<li class="vi-poppable')[0]
        name = re.search(r"<h4[^>]*>(.*?)</h4>", box, re.S)
        said = re.search(r'<p class="default-color[^"]*">(.*?)</p>', box, re.S)
        if not name or not said or flat(name[1]) in out:
            continue
        img = re.search(r'<img [^>]*src="([^"]+)"', box)
        how = [flat(v) for k, v in re.findall(r"<dt[^>]*>(.*?)</dt>\s*<dd[^>]*>(.*?)</dd>", box, re.S) if flat(k) in ("Cast Time", "Range", "Cooldown")]
        out[flat(name[1])] = {"icon": img[1] if img else "", "how": " · ".join(how), "text": flat(said[1])}
    return out


def read_item(answer: str, name: str) -> int:
    """The number of the item of exactly this name, out of Wowhead's suggestions: the most looked at when several share it."""
    found = [r for r in json.loads(answer).get("results", []) if r.get("type") == 3 and r.get("name", "").casefold() == name.casefold()]
    return max(found, key=lambda r: r.get("popularity") or 0)["id"] if found else 0


def item_search(name: str) -> str:
    return "https://www.wowhead.com/search/suggestions-template?" + urllib.parse.urlencode({"q": name})


def identify(rows: list[dict], get=None):
    """Gives its number to each of these that has only a name: each name asked once, and kept a month. A refusal ends it."""
    get = get or (lambda url: fetch(url, 30 * 24 * HOUR))
    found: dict[str, int] = {}
    for r in rows:
        if r.get("id"):
            continue
        name = r["name"]
        if name not in found:
            try:
                found[name] = read_item(get(item_search(name)), name)
            except (OSError, ValueError) as e:
                print(f"wow_armory: {name}: {e}", file=sys.stderr)
                if getattr(e, "code", 0) in (403, 429):            # too many questions: more would keep the door shut
                    return
                found[name] = 0
        r["id"] = found[name]


def worn_of(best: dict) -> list[dict]:
    """Every piece, enchantment and gem a top 50 (or what is kept of one) names."""
    return [r for key in ("slots", "enchants", "gems") for rows in best.get(key, {}).values() for r in rows] + best.get("embellishments", [])


COLORS = {"q0": "#9d9d9d", "q1": "#ffffff", "q2": "#1eff00", "q3": "#0070dd", "q4": "#a335ee", "q5": "#ff8000", "q6": "#e6cc80", "q7": "#00ccff",
          "q9": "#ffd100", "q": "#ffd100"}


class TipReader(html.parser.HTMLParser):
    """A Wowhead tooltip as lines {left, right}, in the small HTML a Qt Text draws; its links, pictures and prices stay out."""
    def __init__(self):
        super().__init__()
        self.lines, self.now, self.side, self.open, self.skip = [], {"left": "", "right": ""}, "left", [], 0

    def end(self):
        if flat(self.now["left"] + self.now["right"]):
            self.lines.append({k: v.strip() for k, v in self.now.items()})
        self.now, self.side = {"left": "", "right": ""}, "left"

    def handle_starttag(self, tag, attrs):
        a = dict(attrs)
        if tag in ("br", "img"):
            if tag == "br":
                self.end()
            return
        if tag in ("table", "tr", "div", "li"):
            self.end()
        self.side = "right" if tag == "th" else "left" if tag == "td" else self.side
        known = next((COLORS[c] for c in (a.get("class") or "").split() if c in COLORS), "")
        styled = re.search(r"color:\s*(#[0-9A-Fa-f]{6})", a.get("style") or "")
        self.open.append((tag, known or (styled[1] if styled else ""), "sellprice" in (a.get("class") or "")))
        self.skip += self.open[-1][2]

    def handle_endtag(self, tag):
        if tag in ("table", "tr", "div", "li"):
            self.end()
        while self.open and any(t == tag for t, *_ in self.open):
            t, _, skipped = self.open.pop()
            self.skip -= skipped
            if t == tag:
                break

    def handle_data(self, data):
        if self.skip or not data.strip("\n\r"):
            return
        color = next((c for _, c, _ in reversed(self.open) if c), "")
        bold = any(t == "b" for t, *_ in self.open)
        text = html.escape(data, quote=False)
        text = f"<b>{text}</b>" if bold else text
        self.now[self.side] += f'<font color="{color}">{text}</font>' if color else text


def tip_lines(tooltip_html: str) -> list[dict]:
    r = TipReader()
    r.feed(tooltip_html)
    r.end()
    for x in r.lines:                                          # how many of the set are worn is not known there: always "(0/5)"
        x["left"] = re.sub(r" ?\(0/\d\)", "", x["left"])
    return r.lines


def read_meta(page: str) -> list[str]:
    """The specs of a role, best first."""
    return [flat(n) for n in re.findall(r'<a class="vi-box ranking-spec-item".*?<h2[^>]*>([^<]+)</h2>', page, re.S)]


def links(text: str) -> list[dict]:
    return [{"id": int(i), "name": flat(n)} for i, n in re.findall(r'<a [^>]*href="[^"]*item=(\d+)[^"]*"[^>]*>(.*?)</a>', text, re.S) if flat(n)]


KINDS = (("Food", r"food"), ("Flask", r"flask|phial"), ("Potion", r"(combat )?potions?$"), ("Mana potion", r"mana potion"),
         ("Health potion", r"health potion"), ("Weapon", r"weapon|oil"), ("Augment rune", r"(augment )?runes?$"))


def section(text: str, key: str) -> str:
    """A titled part of a guide's page."""
    return (re.search(r'id="%s">.*?</div>(.*?)(?=<div class="guide-section-title"|</article>)' % key, text, re.S) or ["", ""])[1]


def read_consumables(page: str) -> dict:
    """{list: [{kind, items, detail}], notes}. One line each in every guide, in paragraphs, a list or a table; `detail` is that
    line when it says more than names (which stat, which hero tree, "do not use one")."""
    out, notes, open_ = [], [], False
    for piece in re.split(r"</(?:p|li|tr|h\d)>", re.sub(r"</td>\s*<td[^>]*>", ": ", section(page, "consumables"))):
        text, items = flat(piece), [{**i, "name": i["name"].replace("’", "'")} for i in links(piece)]
        m = re.match(r"([A-Za-z ]+?) ?: ?(.*)$", text)
        kind = next((k for k, p in KINDS if m and re.match(p, m[1].strip(), re.I)), None)
        if kind:
            out.append({"kind": kind, "items": items, "detail": m[2]})
            open_ = not m[2]                                   # the items come in the lines below
        elif open_ and items:
            out[-1]["items"] += items
            out[-1]["detail"] = "; ".join(filter(None, [out[-1]["detail"], text]))
        elif len(text) >= 40:
            notes.append(re.sub(r"^Note: ?", "", text))
    for o in out:
        rest = o["detail"].replace("’", "'")
        for i in o["items"]:
            rest = rest.replace(i["name"], "")
        if o["items"] and not re.sub(r"\b(or|and)\b|[^A-Za-z0-9]", "", rest):
            o["detail"] = ""
        o["items"] = list({i["id"]: i for i in o["items"]}.values())
    order = [k for k, _ in KINDS]
    return {"list": sorted((o for o in out if o["items"] or o["detail"]), key=lambda o: order.index(o["kind"])), "notes": notes,
            "named": {i["name"].replace("’", "'").lower(): i for i in links(section(page, "consumables"))}}


def by_stat(bag: dict, leading: str) -> dict:
    """The list with what a note says for my own highest stat ("If haste is your highest secondary stat, use X instead")."""
    for note in bag["notes"]:
        plain = note.replace("’", "'")
        for stat, name in re.findall(r"if (crit|haste|mastery|versatility)[\w ]*? is your highest[^,.]*, use ([^.]+?)(?: instead)?\.", plain, re.I):
            it = bag["named"].get(name.lower())
            row = next((o for o in bag["list"] if any(i["name"].lower() in plain.lower() for i in o["items"])), None)
            if it and row and leading.lower().startswith(stat.lower()):
                row["items"], row["detail"] = [{**it, "name": name}], f"{name} (your highest secondary stat is {leading})"
    return bag


def build_for(name: str) -> list[str]:
    """The modes a guide's build is for, by its name; a name that says nothing serves both."""
    mm, raid = re.search(r"Mythic|M\+|AoE", name, re.I), re.search(r"Raid|Single|\bST\b|Cleave", name, re.I)
    return [m for m, yes in (("raid", raid or not mm), ("mm", mm or not raid)) if yes]


def read_method(stats: str, gear: str, intro: str, talents: str) -> dict:
    """The guide: {date, order, enchants: {slot: {best, other}}, gems, consumables, lists: {raid, mm, all}, strengths...}."""
    enchants, lists = {}, {}
    at = stats.find('id="enchants"')
    table = re.search(r"<table.*?</table>", stats[at:], re.S) if at > 0 else None
    for tr in re.findall(r"<tr.*?</tr>", table[0], re.S) if table else []:
        tds = re.findall(r"<td.*?</td>", tr, re.S)
        if len(tds) >= 2 and links(tds[1]):
            name = flat(tds[0])
            enchants[GUIDE_SLOT.get(name.lower(), name)] = {"best": links(tds[1]), "other": links(tds[2]) if len(tds) > 2 else []}
    if not enchants:                                           # most guides write them a line each instead
        for piece in re.split(r"</(?:p|li)>", section(stats, "enchants")):
            m, found = re.match(r"([A-Za-z0-9 -]+?) ?:", flat(piece)), links(piece)
            if m and found:
                enchants.setdefault(GUIDE_SLOT.get(m[1].strip().lower(), m[1].strip()), {"best": found[:1], "other": found[1:]})
    for title, body in re.findall(r"<h3[^>]*>([^<]*Best (?:in Slot )?Gear[^<]*)</h3>(?:(?!<h[23]|<table).)*(<table.*?</table>)", gear, re.S):
        rows = []
        for tr in re.findall(r"<tr.*?</tr>", body, re.S):
            tds = re.findall(r"<td.*?</td>", tr, re.S)
            if len(tds) >= 3 and links(tds[1]):
                name = flat(tds[0])
                rows.append({"slot": GUIDE_SLOT.get(name.lower(), name), **links(tds[1])[0], "source": where_from(flat(tds[2]))})
        lists["raid" if "Raid" in title else "mm" if "Mythic" in title else "all"] = rows
    points = lambda key: [flat(x) for x in re.findall(r"<li[^>]*>(.*?)</li>", (re.search(key + r":?.*?<ul>(.*?)</ul>", intro, re.S) or ["", ""])[1], re.S)]  # noqa: E731
    changes = []
    for title, body in re.findall(r"<h3[^>]*>((?:(?!</h3>).)*Changes(?:(?!</h3>).)*)</h3>(.*?)(?=<h3|<div class=\"guide-section-title\"|</article>)", intro, re.S):
        changes.append({"title": flat(title), "text": flat(re.sub(r"</(p|li)>", " · ", body)).strip(" ·")})
    note = re.search(r'<p class="highlight-block">(.*?)</p>', talents, re.S)
    builds = [{"name": flat(n), "code": c, "for": build_for(flat(n))} for n, c in re.findall(r"<h3[^>]*>((?:(?!</h3>).)*)</h3>(?:(?!<h3).)*?\b(C[A-Za-z0-9+/]{60,})", talents, re.S)]
    order = re.search(r"((?:Item Level|[A-Z][a-z]+)(?: ?(?:&gt;=?|=|>) ?[\w ]+){2,})", section(stats, "stats") or stats[stats.find("Stat Ranking"):])
    text = flat(stats)
    return {"date": (re.search(r"Last Updated: ?(\d+\w* \w+, \d{4})", text) or ["", ""])[1],
            "patch": (re.search(r"Patch ([\d.]+)", text) or ["", ""])[1], "order": html.unescape(order[1]).strip() if order else "",
            "enchants": enchants, "gems": links(section(stats, "gems"))[:4], "consumables": read_consumables(stats) if stats else {"list": [], "notes": [], "named": {}}, "lists": lists,
            "strengths": points("Strengths"), "weaknesses": points("Weaknesses"), "changes": changes[:3],
            "talents": flat(note[1]) if note else "", "builds": builds,
            "tier": flat(section(gear, "tier-sets") or "")[:900]}


# ---- the character's sets ----

def from_page(c: dict) -> list[dict]:
    """The items worn at the last logout, by number."""
    out = []
    for key, *_ in SLOTS:
        g = c["gear"].get(key) or (c["gear"].get("offHand") if key == "offhand" else None)
        if not g:
            continue
        ench = next((e["enchantment_id"] for e in g.get("enchantments", []) if e.get("enchantment_slot", {}).get("type") == "PERMANENT"), 0)
        out.append({"slot": key, "id": g["id"], "ilvl": g.get("level", {}).get("value", 0), "enchant": ench, "bonus": g.get("bonus_list", []),
                    "gems": [s["item"]["id"] for s in g.get("sockets", []) if s.get("item")],
                    "empty": sum(1 for s in g.get("sockets", []) if not s.get("item"))})
    return out


def lists_of(text: str):
    """The log's nested (…) and […] as Python lists."""
    return json.loads(re.sub(r"\(", "[", text).replace(")", "]"))


def from_log(line: str) -> dict | None:
    """COMBATANT_INFO: {guid, spec, items, stats}."""
    m = re.match(r"COMBATANT_INFO,([^,]+),([\d,]+),(\[.*)$", line.strip(), re.S)
    if not m:
        return None
    n = [int(x) for x in m[2].split(",")]
    depth, start, parts = 0, 0, []
    for i, ch in enumerate(m[3]):
        if ch in "[(":
            if depth == 0:
                start = i
            depth += 1
        elif ch in ")]":
            depth -= 1
            if depth == 0:
                parts.append(m[3][start:i + 1])
    gear = next((lists_of(p) for p in parts if re.match(r"\[\(\d+,\d+,\(", p)), None)
    if gear is None:
        return None
    talents = next((lists_of(p) for p in parts if re.match(r"\[\(\d+,\d+,\d+\)", p)), [])
    items = []
    for key, at, *_ in SLOTS:
        if at < len(gear) and gear[at][0]:
            number, ilvl, ench, bonus, gems = gear[at][:5]
            items.append({"slot": key, "id": number, "ilvl": ilvl, "enchant": ench[0] if ench else 0, "bonus": bonus,
                          "gems": gems[0::2], "empty": 0})
    return {"guid": m[1], "spec": n[-1], "items": items, "talents": [t[1:3] for t in talents],
            "stats": {"Critical Strike": n[-13], "Haste": n[-8], "Mastery": n[-6], "Versatility": n[-3]}}


def log_set() -> dict | None:
    """What I wore at the last pull of the newest log."""
    files = glob.glob(os.path.join(glob.escape(GAME), "Logs/WoWCombatLog*.txt"))
    if not files:
        return None
    path = max(files, key=os.path.getmtime)
    if not os.path.getsize(path):
        return None
    with open(path, "rb") as f, mmap.mmap(f.fileno(), 0, access=mmap.ACCESS_READ) as log:
        me = None
        at = len(log)
        while me is None and (at := log.rfind(b",0x511,", 0, at)) > 0:
            me = re.search(rb'(Player-[\w-]+),"([^"]+)"$', log[max(0, at - 200):at])
        if me is None:
            return None
        at = log.rfind(b"COMBATANT_INFO," + me[1] + b",")
        if at < 0:
            return None
        begin, end = log.rfind(b"\n", 0, at) + 1, log.find(b"\n", at)
        line = log[begin:end if end > 0 else len(log)].decode("utf-8", "replace")
    got = from_log(line[line.index("COMBATANT_INFO"):])
    if got is None:
        return None
    stamp = re.match(r"(\d+/\d+/\d+ \d+:\d+:\d+)", line)
    who = me[2].decode().split("-")
    return got | {"name": who[0], "realm": who[1] if len(who) > 1 else "",
                  "at": int(time.mktime(time.strptime(stamp[1], "%m/%d/%Y %H:%M:%S"))) if stamp else int(os.path.getmtime(path))}


def from_addon(who: str) -> list[dict]:
    import wow_sim                                         # it is built on this file: only here
    return wow_sim.game_sets(who)


def level(items: list[dict]) -> int:
    """As the game counts: a two-handed weapon is two pieces."""
    twice = [i["ilvl"] for i in items if i["slot"] == "weapon"] if not any(i["slot"] == "offhand" for i in items) else []
    every = [i["ilvl"] for i in items] + twice
    return round(sum(every) / len(every)) if every else 0


def kind_of(items: list[dict]) -> str:
    return "pvp" if sum(1 for i in items if PVP_NAME.search(i.get("name", ""))) >= 4 else "pve"


# ---- the advice ----

def merged(best: dict, guide: dict, mode: str) -> dict:
    """What to wear in a mode, by the guides' slots: {slot: {items, enchants}}. The raid is Method's; the rest the top 50's."""
    out: dict[str, dict] = {}
    for name, items in best.get("slots", {}).items():
        out.setdefault(name, {"items": [], "enchants": []})["items"] = [dict(i) for i in items]
    for name, items in best.get("enchants", {}).items():
        out.setdefault(name, {"items": [], "enchants": []})["enchants"] = [dict(i) for i in items]
    sources = {bare(r["name"]): r["source"] for key in ("mm", "raid", "all") for r in guide.get("lists", {}).get(key, [])}
    for s in out.values():
        for i in s["items"]:
            i["source"] = sources.get(bare(i["name"]), "Crafted" if i.get("tag") == "Craft" else "")
    if mode == "raid" and guide.get("lists", {}).get("raid"):
        icons = {i["id"]: i for s in out.values() for i in s["items"]}
        for s in out.values():
            s["rest"], s["items"] = s["items"], []
        for r in guide["lists"]["raid"]:
            seen = icons.get(r["id"], {})
            out.setdefault(r["slot"], {"items": [], "enchants": []})["items"].append(
                {"name": seen.get("name", r["name"]), "id": r["id"], "icon": seen.get("icon", ""), "count": seen.get("count", 0), "tag": "Method", "source": r["source"]})
        for s in out.values():                                  # then what the top 50 wear, which is not only raid loot
            here = {i["id"] for i in s["items"]}
            s["items"] += [i for i in s.pop("rest", []) if i["id"] not in here]
            if best.get("raiders"):                            # counted among raiders: what they wear comes before the guide's opinion
                s["items"].sort(key=lambda i: -i["count"])
    if mode in ("raid", "mm"):
        for name, e in guide.get("enchants", {}).items():
            have = out.setdefault(name, {"items": [], "enchants": []})["enchants"]
            for k in e["best"]:
                same = next((h for h in have if bare(h["name"]) == bare(k["name"])), None)
                if same:
                    same["tag"], same["id"] = "Method", same["id"] or k["id"]
                elif mode == "raid":
                    have.insert(0, {"name": k["name"], "id": k["id"], "icon": "", "count": 0, "tag": "Method"})
        if mode == "raid":
            for s in out.values():
                s["enchants"].sort(key=lambda h: (h.get("tag") != "Method", -h["count"]))
    return out


def same_enchant(mine: str, wanted: dict) -> bool:
    """By name; a leg kit shows only its numbers, which are in the kit's own text."""
    if bare(mine) == bare(wanted["name"]):
        return True
    numbers = re.findall(r"\d+", mine) if mine.startswith("+") else []
    return bool(numbers) and all(n in re.findall(r"\d+", wanted.get("use", "")) for n in numbers)


def check(items: list[dict], want: dict, gems: dict) -> list[dict]:
    """Each slot worn against what is wanted there."""
    top_gems = [g for v in gems.values() for g in v]
    total = sum(g["count"] for g in top_gems) or 1
    out = []
    for key, _, name, label in SLOTS:
        it = next((i for i in items if i["slot"] == key), None)
        w = want.get(name, {"items": [], "enchants": []})
        if it is None and (key == "offhand" or not w["items"]):
            continue
        row = {"slot": key, "group": name, "label": label, "item": it, "top": w["items"][:4], "enchants": w["enchants"][:3]}
        # a slot most of the top 50 leave alone is not one to complain about
        share = sum(e["count"] for e in w["enchants"]) / (100 if name == "Rings" else 50)
        needed = bool(w["enchants"]) and (share >= 0.7 or any(e.get("tag") == "Method" for e in w["enchants"]))
        if it:
            mine = it.get("enchant_name", "")
            got = next((e for e in w["enchants"] if mine and same_enchant(mine, e)), None)
            row["enchant"] = {"mine": got["name"] if got else mine,
                              "state": "none" if not w["enchants"] else "missing" if not mine else "ok" if got and (got is w["enchants"][0] or got["count"] >= 0.25 * w["enchants"][0]["count"] > 0) else "other"}
            if row["enchant"]["state"] == "missing" and not needed:
                row["enchant"]["state"] = "optional"
            row["gems"] = [{**g, "state": "ok" if any(t["id"] == g["id"] and t["count"] >= 0.08 * total for t in top_gems) or not top_gems else "other"} for g in it.get("gem_items", [])]
            row["empty"] = it.get("empty", 0)
            # one a good part of the top 50 wears is no mistake either
            row["wanted"] = any(t["id"] == it["id"] and (t.get("tag") == "Method" or t["count"] >= 8) for t in w["items"])
        out.append(row)
    return out


def tier_of(items: list[dict], best: dict) -> dict:
    """The season's set: how many pieces are on and where the top 50 wear the others. Nothing when they do not use it."""
    slots = {name: {t["id"] for t in top if t["tag"] == "Set"} for name, top in best.get("slots", {}).items()
             if name in ("Head", "Shoulders", "Chest", "Hands", "Legs") and any(t["tag"] == "Set" and t["count"] >= 25 for t in top)}
    if len(slots) < 4 or not items:
        return {"wanted": "", "have": 0, "lack": []}
    group = {key: (name, label) for key, _, name, label in SLOTS}
    # by the set's name: some of its pieces may be in slots the top 50 fill with something else
    ids = set().union(*slots.values())
    name = next((i["set"] for i in items if i["id"] in ids and i["set"]), "")
    on = {group[i["slot"]][0] for i in items if i["id"] in ids or (name and i["set"] == name and i["slot"] in ("head", "shoulder", "chest", "hand", "leg"))}
    return {"wanted": name or "Class set", "have": len(on), "lack": [label for n, label in group.values() if n in slots and n not in on]}


def references(best: dict, season: dict, mode: str) -> list[dict]:
    """What to compare the secondary stats with. Nobody publishes a top 50 of raiders: in raid it is the profile SimulationCraft ships."""
    top = {k: v["rating"] for k, v in (best.get("stats") or {}).items()}
    raid = season.get("stats") or {}
    if mode in PVP:
        out = [{"id": mode, "label": MODES[mode], "who": "the average of the top 50", "stats": top}]
    else:
        out = [{"id": "raid", "label": "Raid", "who": "SimulationCraft's raid profile", "stats": raid},
               {"id": "mm", "label": "Mythic+", "who": "the average of the top 50 in Mythic+", "stats": top}]
    return [r for r in out if any(r["stats"].values())]


def steps(rows: list[dict], stats: dict, best: dict, tier: dict, mode: str, season: dict | None = None) -> list[dict]:
    """What to do, the cheapest and heaviest first: [{kind, title, why, slot}]."""
    out = []
    who = "of the top 50 in Mythic+" if mode == "raid" else "of the top 50"             # nobody publishes a top 50 of raiders
    for r in rows:
        if not r["item"]:
            out.append({"kind": "item", "p": 100, "slot": r["slot"], "title": f"{r['label']}: empty", "why": "Nothing equipped."})
            continue
        e, first = r["enchant"], r["enchants"][0]["name"] if r["enchants"] else ""
        w = WEIGHT.get(r["group"], 1)
        if e["state"] == "missing":
            out.append({"kind": "enchant", "p": 90 + w, "slot": r["slot"], "item": r["enchants"][0] if first else None, "title": f"{r['label']}: no enchantment", "why": f"Put {first} on it."})
        elif e["state"] == "other":
            out.append({"kind": "enchant", "p": 55 + 10 * w, "slot": r["slot"], "item": r["enchants"][0], "title": f"{r['label']}: change the enchantment", "why": f"You have {e['mine']}; the best is {first}."})
        if r["empty"]:
            out.append({"kind": "gem", "p": 88, "slot": r["slot"], "title": f"{r['label']}: empty socket", "why": "Put a gem in it."})
    # the gems together: the special one and the rest
    gems = best.get("gems", {})
    worn = [g for r in rows if r["item"] for g in r["gems"]]
    special = next(((k, v) for k, v in gems.items() if k != "Prismatic" and v and v[0]["count"] >= 25), None)
    if special and worn and not any(g["id"] == t["id"] for g in worn for t in special[1]):
        out.append({"kind": "gem", "p": 80, "slot": "", "item": special[1][0], "title": f"The unique gem is missing ({special[0]})", "why": f"One in the whole set: {special[1][0]['name']}."})
    plain = (gems.get("Prismatic") or [None])[0]
    wrong = sorted({g["name"] for r in rows if r["item"] for g in r["gems"] if g["state"] == "other"
                    and not (special and any(g["id"] == t["id"] for t in special[1]))})
    if plain and wrong:
        out.append({"kind": "gem", "p": 60, "slot": "", "item": plain, "title": "Change the gems", "why": f"{', '.join(wrong)}: the most used is {plain['name']}."})
    if tier["wanted"] and tier["have"] < 4:
        out.append({"kind": "item", "p": 85, "slot": "", "title": f"Season set: {tier['have']} of 4 pieces", "why": f"{tier['wanted']}. Missing: {', '.join(tier['lack'])}. The Catalyst turns pieces you already have into it."})
    high = max((r["item"]["ilvl"] for r in rows if r["item"]), default=0)
    taken = {x["item"]["id"] for x in rows if x["item"]}
    raise_ = []
    for r in rows:
        it = r["item"]
        if not it:
            continue
        w = WEIGHT.get(r["group"], 1)
        goal = None if r["wanted"] else next((x for x in r["top"] if x["id"] not in taken and (x["count"] >= 10 or x.get("tag") == "Method")), None)
        t = it.get("track")
        if t and t[1] < t[2] and not goal:                      # not worth it on a piece to be replaced
            raise_.append((-w, it["ilvl"], f"{r['label']} ({t[0]} {t[1]}/{t[2]})"))
        if goal:
            taken.add(goal["id"])
            how = f"{goal['count']} {'of the top 50 raiders' if best.get('raiders') else who} wear it" if goal["count"] else "Method's pick"
            where = {"": "", "Crafted": " Crafted."}.get(goal.get("source", ""), f" From: {goal.get('source')}.")
            out.append({"kind": "item", "p": 20 + 12 * w + min(15, high - it["ilvl"]) + goal["count"] / 10, "slot": r["slot"], "item": {**goal, "ilvl": it["ilvl"]},
                        "title": f"{r['label']}: look for {goal['name']}", "why": f"{how}. It replaces {it['name']} ({it['ilvl']}).{where}"})
    if raise_:
        out.append({"kind": "upgrade", "p": 65, "slot": "", "title": "Upgrade these pieces", "why": ", ".join(x for *_, x in sorted(raise_)) + "."})
    # the balance of the secondary stats, by share: the totals grow with the gear
    aim = references(best, season or {}, mode)
    aim = next((r for r in aim if r["id"] == mode), aim[0] if aim else {"stats": {}, "who": ""})
    want = aim["stats"]
    if stats and sum(want.values()) and sum(stats.values()):
        gap = {k: want.get(k, 0) / sum(want.values()) - stats.get(k, 0) / sum(stats.values()) for k in STATS}
        low, over = max(gap, key=gap.get), min(gap, key=gap.get)
        if gap[low] >= 0.1:
            out.append({"kind": "stats", "p": 15, "slot": "", "title": f"Too little {low}, too much {over}",
                        "why": f"You: {stats.get(low, 0)} and {stats.get(over, 0)}. {aim['who'][0].upper() + aim['who'][1:]}: {want.get(low, 0)} and {want.get(over, 0)}. Between two pieces of the same level, prefer {low}."})
    out.sort(key=lambda s: -s["p"])
    return [{k: v for k, v in s.items() if k != "p"} for s in out]


def compare_talents(spec: dict | None, best: dict) -> dict:
    """My loadout closest to the top 50's, and what it has different."""
    talents = best.get("talents", {})
    hero = max(best.get("hero", {"": 0}), key=best.get("hero", {"": 0}).get)
    common = {t["name"]: t for k, v in talents.items() if not k.endswith("Hero Talents") for t in v}
    must = {n for n, t in common.items() if t["count"] >= 40}
    out = {"hero": hero, "heroes": best.get("hero", {}), "top": sorted(common.values(), key=lambda t: -t["count"])}
    found = []
    for n, l in enumerate((spec or {}).get("loadouts", [])):
        mine = {t["name"]: t for k in ("classTalents", "specTalents") for t in l.get(k, [])}
        for t in (spec or {}).get("pvpTalents", []):            # chosen apart from the loadouts
            mine.setdefault(t["name"], t)
        found.append({"n": n + 1, "active": l.get("active", False), "hero": (l.get("heroTalentTree") or {}).get("name", ""), "code": l.get("talentLoadoutCode", ""),
                      "lack": [common[x] for x in sorted(must - set(mine), key=lambda x: -common[x]["count"])],
                      "extra": [{"name": x, "icon": (mine[x].get("icon") or {}).get("url", ""), "count": common[x]["count"]} for x in mine if x in common and common[x]["count"] <= 10]})
    if found and must:
        out["mine"] = min(found, key=lambda l: (l["hero"].lower() != hero.lower(), len(l["lack"]) + len(l["extra"])))
    return out


# ---- fetching ----

def copy_of(url: str, name: str | None = None) -> Path:
    return CACHE / ((name or hashlib.sha1(url.encode()).hexdigest()[:20]) + ".gz")


def download(url: str) -> str:
    ask = urllib.request.Request(url, headers={"User-Agent": "Mozilla/5.0 (X11; Linux x86_64)", "Accept-Encoding": "gzip"})
    with urllib.request.urlopen(ask, timeout=20) as r:                                                          # noqa: S310
        body = r.read()
        return (gzip.decompress(body) if r.headers.get("Content-Encoding") == "gzip" else body).decode("utf-8", "replace")


def fetch(url: str, keep: float, name: str | None = None) -> str:
    """A page, kept on disk; an old copy is better than none."""
    path = copy_of(url, name)
    try:
        if time.time() - path.stat().st_mtime < keep:
            return gzip.decompress(path.read_bytes()).decode("utf-8")
    except OSError:
        pass
    try:
        text = download(url)
    except (OSError, urllib.error.URLError):
        if path.exists():
            return gzip.decompress(path.read_bytes()).decode("utf-8")
        raise
    try:                                                   # Windows refuses to replace a file another one has open
        CACHE.mkdir(parents=True, exist_ok=True)
        tmp = path.with_suffix(f".{os.getpid()}.{id(text)}.tmp")
        tmp.write_bytes(gzip.compress(text.encode()))
        tmp.replace(path)
    except OSError as e:
        print(f"wow_armory: not kept: {e}", file=sys.stderr)
    return text


def tooltip(number: int, bonus=(), ench: int = 0, gems=(), ilvl: int = 0) -> dict:
    ask = [f"{k}={v}" for k, v in (("bonus", ":".join(map(str, bonus))), ("ench", ench), ("gems", ":".join(map(str, gems))), ("ilvl", ilvl)) if v]
    try:
        return read_tooltip(json.loads(fetch(f"https://nether.wowhead.com/tooltip/item/{number}" + ("?" + "&".join(ask) if ask else ""), 30 * 24 * HOUR)))
    except (OSError, ValueError):
        return {}


def item_tip(ref: dict) -> dict:
    """The tooltip of a piece as it is: ref is {id, bonus, ench, gems, ilvl}."""
    join = lambda v: ":".join(str(int(x)) for x in v or [])                                                        # noqa: E731
    ask = [f"{k}={v}" for k, v in (("bonus", join(ref.get("bonus"))), ("ench", int(ref.get("ench") or 0)), ("gems", join(ref.get("gems"))), ("ilvl", int(ref.get("ilvl") or 0))) if v]
    d = json.loads(fetch(f"https://nether.wowhead.com/tooltip/item/{int(ref['id'])}" + ("?" + "&".join(ask) if ask else ""), 30 * 24 * HOUR))
    return {"ok": True, "icon": icon(d.get("icon", "")), "quality": d.get("quality", 1), "lines": tip_lines(d.get("tooltip", ""))}


def abilities(cls: str, spec: str) -> dict[str, dict]:
    return read_abilities(quiet(fetch, f"https://murlok.io/{cls}/{spec}/m+", 7 * 24 * HOUR))


def portrait(who: str) -> dict:
    """What the list of characters shows of one: its picture, class, spec and level."""
    realm, name = who.split("/", 1)
    try:
        c = read_page(fetch(f"https://worldofwarcraft.blizzard.com/en-us/character/{region()}/{realm}/{urllib.parse.quote(name)}", 24 * HOUR))["character"]
        return {"avatar": c["avatar"]["url"], "level": c["level"], "class": c["class"]["name"], "spec": c["spec"]["name"]}
    except (OSError, ValueError, KeyError, TypeError, AttributeError) as e:                                        # deleted, renamed, never seen
        print(f"wow_armory: {who}: {type(e).__name__}", file=sys.stderr)
        return {"avatar": "", "level": 0, "class": "", "spec": ""}


def quiet(call, *args, default=""):
    try:
        return call(*args)
    except (OSError, ValueError) as e:
        print(f"wow_armory: {args[0] if args else call}: {e}", file=sys.stderr)
        return default


def name_items(items: list[dict], pool) -> list[dict]:
    tips = pool.map(lambda i: tooltip(i["id"], i["bonus"], i["enchant"], i["gems"], i["ilvl"]), items)
    gems = {g for i in items for g in i["gems"]}
    names = dict(zip(gems, pool.map(tooltip, gems)))
    out = []
    for i, t in zip(items, tips):
        out.append({**i, "name": t.get("name", f"item {i['id']}"), "icon": t.get("icon", ""), "quality": t.get("quality", 4), "track": t.get("track"),
                    "set": t.get("set", ""), "enchant_name": t.get("enchant", "") or ("?" if i["enchant"] else ""), "stats": t.get("stats", {}),
                    "empty": i["empty"] or t.get("empty", 0),
                    "gem_items": [{"id": g, "name": names[g].get("name", str(g)), "icon": names[g].get("icon", "")} for g in i["gems"]]})
    return out


def characters() -> list[dict]:
    """Those that played on this machine, the last one first."""
    found = {}
    for d in glob.glob(os.path.join(glob.escape(GAME), "WTF/Account/*/*/*/")):
        realm, name = Path(d).parts[-2:]
        if realm == "SavedVariables":
            continue
        found[f"{slug(realm)}/{name.lower()}"] = max([os.path.getmtime(f) for f in glob.glob(glob.escape(d) + "*") if os.path.isfile(f)] or [0])
    return [{"id": k, "name": k.split("/")[1].capitalize(), "realm": k.split("/")[0]} for k in sorted(found, key=found.get, reverse=True)]


def region() -> str:
    try:
        m = re.search(r'SET portal "(\w+)"', Path(GAME, "WTF/Config.wtf").read_text(encoding="utf-8", errors="replace"))
        return m[1].lower() if m else "us"
    except OSError:
        return "us"


def remember(who: str, new: list[dict]) -> dict:
    """The last set seen of each spec and kind: {"retribution/pve": {...}}."""
    path = STATE / "sets.json"
    try:
        everyone = json.loads(path.read_text(encoding="utf-8"))
    except (OSError, ValueError):
        everyone = {}
    mine = everyone.setdefault(who, {})
    for s in new:
        key = f"{s['spec']}/{s['kind']}"
        if s["items"] and s["at"] >= mine.get(key, {}).get("at", 0):
            mine[key] = s
    STATE.mkdir(parents=True, exist_ok=True)
    tmp = path.with_suffix(f".{os.getpid()}.tmp")
    tmp.write_text(json.dumps(everyone, ensure_ascii=False), encoding="utf-8")
    tmp.replace(path)
    return mine


def page_stats(c: dict) -> dict:
    out = {}
    for g in c.get("stats", {}).get("groups", []):
        for s in g.get("stats", []):
            name = {"CRITICALSTRIKE": "Critical Strike", "HASTE": "Haste", "MASTERY": "Mastery", "VERSATILITY": "Versatility"}.get(s.get("enum"))
            if name:
                rating = (s.get("details") or {}).get("rating") or s.get("value") or {}
                out[name] = round(rating.get("value", 0))
    return out


def sheet(who: str | None, spec: str | None, mode: str, fresh: bool) -> dict:
    log = log_set()
    everyone = characters()
    if not who:
        playing = f"{slug(re.sub(r'(?<=[a-z])(?=[A-Z])', ' ', log['realm']))}/{log['name'].lower()}" if log else ""
        who = playing if any(c["id"] == playing for c in everyone) else everyone[0]["id"] if everyone else ""
    if "/" not in who:
        raise ValueError("no character found: log in to the game once on this machine")
    realm, name = who.split("/", 1)
    with concurrent.futures.ThreadPoolExecutor(12) as pool:
        faces = [pool.submit(portrait, x["id"]) for x in everyone[:8]]
        c = read_page(fetch(f"https://worldofwarcraft.blizzard.com/en-us/character/{region()}/{realm}/{urllib.parse.quote(name)}",
                            0 if fresh else 5 * 60))["character"]
        cls = c["class"]["slug"]
        sets = [{"spec": c["spec"]["slug"], "at": c["lastUpdatedTimestamp"]["epoch"] // 1000, "from": "site", "items": name_items(from_page(c), pool), "stats": page_stats(c)}]
        if log and slug(log["name"]) == name and SPECS.get(log["spec"], ("",))[0] == cls:
            sets.append({"spec": SPECS[log["spec"]][1], "at": log["at"], "from": "log", "items": name_items(log["items"], pool), "stats": log["stats"], "talents": log["talents"]})
        for g in quiet(from_addon, who, default=[]):
            if g["class"] == cls and g["items"]:
                # an older addon did not say the ratings: the pieces' own, added up
                items = name_items(g["items"], pool)
                sets.append({**g, "items": items, "stats": g["stats"] or {k: sum(i["stats"].get(k, 0) for i in items) for k in STATS}})
        for s in sets:
            s["kind"], s["class"] = kind_of(s["items"]), cls
        now = max(sets, key=lambda s: s["at"])["spec"]
        kept = remember(who, sets)
        spec = spec if (cls, spec) in ROLE else now
        role = ROLE[(cls, spec)]
        kind = "pvp" if mode in PVP else "pve"
        worn = kept.get(f"{spec}/{kind}")
        base = f"https://www.method.gg/guides/{spec}-{cls}"
        bracket = "m+" if mode in ("raid", "mm") else mode
        ask = [pool.submit(quiet, fetch, u, k) for u, k in (
            (f"https://murlok.io/{cls}/{spec}/{bracket}", 8 * HOUR), (f"{base}/stats-races-and-consumables", 24 * HOUR), (f"{base}/gearing", 24 * HOUR),
            (base, 24 * HOUR), (f"{base}/talents", 24 * HOUR), (f"https://murlok.io/rankings/specs/{role}/{bracket}", 8 * HOUR))]
        raiders = pool.submit(quiet, wow_logs.top, cls, spec, role, default={}) if mode == "raid" else None
        top, *guide, meta = [a.result() for a in ask]
        best = read_murlok(top) if top else {}
        if not best.get("talents"):                            # the site changed its pages: as if it had not answered
            best = {}
        shown = [r for k in ("slots", "enchants", "gems") for v in best.get(k, {}).values() for r in v[:6]] + best.get("embellishments", [])[:6]
        list(pool.map(lambda r: identify([r]), shown))
        logs = raiders.result() if raiders else {}
        if logs.get("slots"):                                  # raiders' own pieces instead of Mythic+'s
            best["slots"], best["raiders"] = logs["slots"], True
        guide = read_method(*guide) if any(guide) else {}
        want = merged(best, guide, mode)
        legs = want.get("Legs", {}).get("enchants", [])
        for e, t in zip(legs, pool.map(lambda e: tooltip(e["id"]) if e["id"] else {}, legs)):
            e["use"] = t.get("use", "")
        items = worn["items"] if worn else []
        rows = check(items, want, best.get("gems", {}))
        bare_icons = [i for r in rows for i in r["top"] if not i["icon"] or not i["source"]]
        for i, t in zip(bare_icons, pool.map(lambda i: tooltip(i["id"]), bare_icons)):
            i["icon"], i["source"] = i["icon"] or t.get("icon", ""), i["source"] or t.get("source", "")
        # what to carry, for the spec asked and the others of the class
        others = [s for s in c["specs"] if s["id"] != spec]
        pages = pool.map(lambda s: quiet(fetch, f"https://www.method.gg/guides/{s['id']}-{cls}/stats-races-and-consumables", 24 * HOUR), others)
        leading = max(worn["stats"], key=worn["stats"].get) if worn and any(worn["stats"].values()) else ""
        carry = [{"id": spec, **by_stat(guide.get("consumables", {"list": [], "notes": [], "named": {}}), leading)}] + [{"id": s["id"], **read_consumables(p)} for s, p in zip(others, pages)]
        food = [i for b in carry for k in b["list"] for i in k["items"]]
        for i, t in zip(food, pool.map(lambda i: tooltip(i["id"]), food)):
            i["icon"], i["name"] = t.get("icon", ""), t.get("name") or i["name"]
        everyone = [{**x, **f.result()} for x, f in zip(everyone, faces)]
    tier = tier_of(items, best)
    pretty = f"{spec} {cls}".replace("-", " ").title()
    ranks = read_meta(meta) if meta else []
    ratings = c.get("pvp", {}).get("ratings", {})
    shuffle = [s for s in ratings.get("shuffle", {}).get("specs", []) if s["specialization"]["slug"] == spec]
    season = wow_simc.season_profile(cls, spec)
    known = abilities(cls, spec)
    for l in (l for s in c["specs"] if s["id"] == spec for l in s.get("loadouts", [])):          # the game's own words for mine
        for t in (t for k in ("classTalents", "specTalents", "heroTalents") for t in l.get(k) or []):
            known[t["name"]] = {"icon": (t.get("icon") or {}).get("url", ""), "how": " · ".join(filter(None, (t.get("cast"), t.get("range"), t.get("cooldown")))),
                                "text": re.sub(r"\s*\r?\n\s*", "\n", t.get("description") or "")}
    talents = compare_talents(next((s for s in c["specs"] if s["id"] == spec), None), best)
    return {
        "ok": True, "mode": mode, "spec": spec, "role": role, "characters": everyone,
        "character": {"id": who, "name": c["name"], "realm": c["realm"]["name"], "race": c["race"]["name"], "class": c["class"]["name"], "level": c["level"],
                      "guild": (c.get("guild") or {}).get("name", ""), "avatar": c["avatar"]["url"], "render": c["render"]["foreground"]["url"], "now": now,
                      "mm": (c.get("dungeonRating") or {}).get("rating", 0), "solo": shuffle[0]["rating"] if shuffle else 0,
                      "2v2": ratings.get("2v2", {}).get("rating", 0), "3v3": ratings.get("3v3", {}).get("rating", 0),
                      "raids": [{"name": r["name"], "best": next((f"{d['count']}/{d['total']} {d['name']}" for d in reversed(r["difficulties"]) if d["count"]), "")}
                                for r in c.get("pve", {}).get("raids", [])][-3:]},
        "specs": [{"id": s["id"], "name": s["name"], "icon": s["icon"]["url"]} for s in c["specs"]],
        "set": {"at": worn["at"], "from": worn["from"], "ilvl": level(items), "stats": worn["stats"]} if worn else None,
        "rows": rows, "steps": steps(rows, worn["stats"], best, tier, mode, season) if worn else [], "references": references(best, season, mode), "tier": tier,
        "raiders": {k: logs[k] for k in ("players", "raid", "level", "at")} if logs.get("slots") else None,
        "best": {k: best.get(k) for k in ("stats", "order", "gems", "embellishments", "races", "updated", "rating")},
        "talents": talents, "guide": {k: guide.get(k) for k in ("date", "patch", "order", "gems", "consumables", "strengths", "weaknesses", "changes", "talents", "tier", "builds")},
        "carry": [{**{k: b[k] for k in ("id", "list", "notes")}, "name": s["name"], "icon": s["icon"]["url"]} for b in carry for s in c["specs"] if s["id"] == b["id"]],
        "leading": leading, "abilities": known,
        "loadouts": [{"name": f"Loadout {n} ({(l.get('heroTalentTree') or {}).get('name', '')})", "code": l.get("talentLoadoutCode", ""), "active": l.get("active", False)}
                     for n, l in enumerate(next((s for s in c["specs"] if s["id"] == spec), {}).get("loadouts", []), 1) if l.get("talentLoadoutCode")],
        "rank": {"place": ranks.index(pretty) + 1, "of": len(ranks), "first": ranks[:3], "in": MODES["mm" if mode == "raid" else mode]} if pretty in ranks else None,
        "sources": [u for u, ok in ((f"https://murlok.io/{cls}/{spec}/{bracket}", best), (base, guide)) if ok]}


TOLD = """You are a World of Warcraft coach. Below is a character's sheet (JSON), compared with the top 50 players of the same
spec and with a guide. Write in plain English, in simple markdown, to the character's owner:
1) what is strong about this spec in this patch and mode, and why; 2) what to do first with the gear, with the reason for
each step; 3) enchantments and gems; 4) consumables, following the guide's conditions with the owner's own stats; 5) talents.
Use only what is in the sheet: do not make up numbers, items or sources, and say when something is missing. At most 450 words,
short sentences.

"""


def claude() -> str:
    """Its installer's folder is not always in the PATH of a program opened from a menu."""
    own = Path.home() / ".local/bin" / ("claude.exe" if sys.platform == "win32" else "claude")
    return shutil.which("claude") or str(own)


def explain(s: dict) -> dict:
    """The sheet in Claude's words. Kept while the sheet says the same."""
    facts = {k: s[k] for k in ("mode", "spec", "steps", "tier", "best", "guide", "rank", "set")}
    facts["talents"] = {k: s["talents"].get(k) for k in ("hero", "heroes")} | \
        {"closest_saved_loadout": {k: v for k, v in s["talents"].get("mine", {}).items() if k != "active"}}
    facts["highest_secondary_stat"] = s["leading"]
    facts["gear"] = [{"slot": r["label"], "item": (r["item"] or {}).get("name"), "stats": (r["item"] or {}).get("stats"), "enchant": r.get("enchant"),
                      "gems": [g["name"] for g in r.get("gems", [])], "best": [t["name"] for t in r["top"][:2]]} for r in s["rows"]]
    text = json.dumps(facts, ensure_ascii=False)
    path = CACHE / f"told-{hashlib.sha1(re.sub(r'\"(updated|at)\": [^,}]+', '', TOLD + text).encode()).hexdigest()[:20]}.md"
    if path.exists():
        return {"ok": True, "text": path.read_text(encoding="utf-8")}
    CACHE.mkdir(parents=True, exist_ok=True)
    try:
        r = subprocess.run([claude(), "-p", "--model", "sonnet", "--tools", "", "--strict-mcp-config", "--settings", '{"language": "english"}', "--output-format", "json"],
                           input=TOLD + text, capture_output=True, text=True, encoding="utf-8", timeout=180, cwd=CACHE, check=False)
        got = json.loads(r.stdout)
    except (OSError, ValueError, subprocess.TimeoutExpired) as e:
        return {"ok": False, "error": f"Claude did not answer: {type(e).__name__}"}
    if got.get("is_error") or not got.get("result"):
        return {"ok": False, "error": str(got.get("result") or "Claude did not answer")[:300]}
    path.write_text(got["result"], encoding="utf-8")
    return {"ok": True, "text": got["result"]}


def main(argv: list[str]) -> int:
    p = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    p.add_argument("what", choices=("sheet", "explain", "tip"))
    p.add_argument("--ref", default="", help="tip: the piece, {id, bonus, ench, gems, ilvl}")
    p.add_argument("--character")
    p.add_argument("--spec")
    p.add_argument("--mode", choices=list(MODES), default="raid")
    p.add_argument("--fresh", action="store_true")
    a = p.parse_args(argv)
    sys.stdout.reconfigure(encoding="utf-8")               # a pipe on Windows is cp1252
    try:
        out = item_tip(json.loads(a.ref)) if a.what == "tip" else sheet(a.character, a.spec, a.mode, a.fresh)
        if a.what == "explain":
            out = explain(out)
    except urllib.error.HTTPError as e:
        out = {"ok": False, "error": "character not found on the WoW site" if e.code == 404 else f"the WoW site answered {e.code}"}
    except (OSError, ValueError, KeyError) as e:
        out = {"ok": False, "error": f"{type(e).__name__}: {e}" if isinstance(e, KeyError) else str(e)}
    print(json.dumps(out, ensure_ascii=False))
    return 0 if out["ok"] else 1


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
