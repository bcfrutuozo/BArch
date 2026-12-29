import re
import sys
import unittest
import urllib.error
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
import wow_armory as a  # noqa: E402


def card(name, number, count, tag=""):
    extra = f'<li class="vi-media-object vi-x"> {tag} </li>' if tag else ""
    return (f'<li class="vi-poppable"> <a href="https://www.wowhead.com/item={number}"> <h4 class="h3">{name}</h4> <ul>{extra}'
            f'<li class="vi-media-object vi-x"> <svg><path d="M1 2"/></svg> {count} </li></ul> <img alt="x" src="https://i/{number}.jpg"> </a> </li>')


def section(ident, body):
    return f'<section class="vi-tiles" id="{ident}"><div id="" class="vi-markdown"><h2>{ident.title()}</h2></div>{body}</section>'


def tree(kind, title, name, count):
    return (f'<div class="vi-box talent-tree-{kind} talent-tree-scroll"> <h3 class="vi-media-object"> <img alt="" src="https://i/c.jpg"> {title} </h3>'
            f'<img alt="{name}" class="talent-active" loading="lazy" src="https://i/t.jpg"> <p>{count}</p>')


MURLOK = ('<h1>Builds</h1><p>From 4153 to 4370 Updated 3 hours ago</p>'
          + section("stats", '<h3>Secondary Stats</h3> <dl> <dd>+52%</dd> <dd class="comment">+1,210</dd> <dt class="comment">Mastery</dt>'
                    '<dd>+21%</dd> <dd class="comment">+820</dd> <dt class="comment">Haste</dt> </dl> <ol> <li class="h3">Mastery</li> <li class="h3">Haste</li> </ol>')
          + section("talents", tree("class", "Paladin", "Judge&#39;s Word", 50) + tree("hero", "Templar", "Hammer", 3))
          + section("gear", '<h3 class="vi-media-object"> <svg><path d="M1 2"/></svg> Head </h3><ol>' + card("Tier Helm", 1, 45, "Set") + card("Other&#39;s Helm", 2, 5) + "</ol>")
          + section("enchantments", "<h3>Legs</h3><ol>" + card("Forest Kit", 9, 48) + "</ol>")
          + section("gems", "<h3>Prismatic</h3><ol>" + card("Peridot", 20, 179) + "</ol>"))

LOG = ("COMBATANT_INFO,Player-60-A,1,2552,217,46123,664,0,0,0,0,1025,1025,1025,0,61,1327,1327,1327,249,351,250,250,250,2964,70,"
       "[(81521,114828,1),(81523,102493,1)],(0,204018,216868,210256),"
       "[(268229,321,(8017,0,0),(40,13696),()),(275531,321,(),(6652),(240983,295)),(0,0,(),(),())],[Player-60-A,406064,1],185,0,0,0")


def item(slot, number, **k):
    return {"slot": slot, "id": number, "ilvl": 300, "name": f"Item {number}", "enchant_name": "", "gem_items": [], "empty": 0, "track": None, "set": "", "stats": {}} | k


def want(name, *tops, enchants=()):
    return {name: {"items": [{"name": n, "id": i, "icon": "", "count": c, "tag": t, "source": ""} for n, i, c, t in tops],
                   "enchants": [{"name": n, "id": 0, "icon": "", "count": c, "tag": ""} for n, c in enchants]}}


class Sources(unittest.TestCase):
    def test_murlok(self):
        m = a.read_murlok(MURLOK)
        self.assertEqual([(x["name"], x["id"], x["count"], x["tag"]) for x in m["slots"]["Head"]], [("Tier Helm", 0, 45, "Set"), ("Other's Helm", 0, 5, "")])
        self.assertEqual((m["updated"], m["rating"]), ("3 hours ago", "4153 to 4370"))
        self.assertEqual((m["stats"]["Mastery"]["rating"], m["order"], m["hero"]), (1210, ["Mastery", "Haste"], {"Templar": 3}))
        self.assertEqual((m["talents"]["Paladin Talents"][0]["name"], m["gems"]["Prismatic"][0]["name"]), ("Judge's Word", "Peridot"))
        self.assertEqual(a.read_murlok("<html>changed</html>")["slots"], {})

    def test_log(self):
        got = a.from_log(LOG)
        self.assertEqual((got["guid"], got["spec"]), ("Player-60-A", 70))
        self.assertEqual(got["stats"], {"Critical Strike": 1025, "Haste": 1327, "Mastery": 351, "Versatility": 250})
        self.assertEqual([(i["slot"], i["id"], i["enchant"], i["gems"]) for i in got["items"]], [("head", 268229, 8017, []), ("neck", 275531, 0, [240983])])

    def test_tooltip(self):
        t = a.read_tooltip({"name": "Greaves", "quality": 4, "icon": "INV_x", "tooltip": 'Upgrade Level: Myth <!--uindex-->2/6</span><!--ilvl-->334</span>'
                            '<!--rtg36-->134 Haste</span><span class="q2"><!--ee15:0:80-->+41 Agility/Strength &amp; +115 Stamina <img src="x"></span>'
                            '<a href="/item-set=2062/x" class="q">Radiance</a>Dropped by: Zul&#39;jan</div>'})
        self.assertEqual((t["ilvl"], t["track"], t["enchant"], t["set"], t["source"], t["stats"]),
                         (334, ["Myth", 2, 6], "+41 Agility/Strength & +115 Stamina", "Radiance", "Zul'jan", {"Haste": 134}))

    def test_names(self):
        self.assertEqual(a.bare("Enchanted: Enchant Ring - Zul’jin's Mastery |A:Prof:20|a"), "zul'jin's mastery")
        self.assertEqual((a.slug("Area 52"), a.slug("Quel'Thalas")), ("area-52", "quelthalas"))
        self.assertTrue(a.same_enchant("+41 Agility/Strength & +115 Stamina", {"name": "Forest Kit", "use": "by 41. gains 115 Stamina."}))
        self.assertFalse(a.same_enchant("+30 Agility/Strength", {"name": "Forest Kit", "use": "by 41."}))


def consumables(*lines):
    link = lambda m: f'<a href="https://www.wowhead.com/ptr/item={m[1]}/x">{m[2]}</a>'                             # noqa: E731
    return '<div id="consumables"><h2>Consumables</h2></div>' + re.sub(r"\[(\d+) ([^]]+)]", link, "".join(lines)) + "</article>"


class Consumables(unittest.TestCase):
    def test_paragraphs(self):
        got = a.read_consumables(consumables(
            "<p><strong>Flasks:</strong> [2 Flask A] (Crit), [3 Flask B] (Haste)</p>", "<p><b>Food: [1 Royal Roast]</b></p>", "<p><b>Potions: </b>[4 Light’s Potential] / [5 Draught]</p>",
            "<p><b>Weapon Oil:</b> DO NOT use a weapon oil.</p>", "<p>Note: [4 Light’s Potential] is better if haste is your highest stat.</p>"))
        self.assertEqual([(o["kind"], [i["id"] for i in o["items"]], o["detail"]) for o in got["list"]],
                         [("Food", [1], ""), ("Flask", [2, 3], "Flask A (Crit), Flask B (Haste)"), ("Potion", [4, 5], ""), ("Weapon", [], "DO NOT use a weapon oil.")])
        self.assertEqual(got["notes"], ["Light’s Potential is better if haste is your highest stat."])

    def test_table_and_list_below_its_label(self):
        got = a.read_consumables(consumables("<table><tr><td><b>Type</b></td> <td>Consumable</td></tr><tr><td>Health Potion</td>\n<td>[7 Healer]</td></tr></table>",
                                             "<p>Flasks:</p><ul><li>Sun - [2 Flask A]</li><li>Moon - [3 Flask B]</li></ul>"))
        self.assertEqual([(o["kind"], len(o["items"]), o["detail"]) for o in got["list"]], [("Flask", 2, "Sun - Flask A; Moon - Flask B"), ("Health potion", 1, "")])
        self.assertEqual(a.read_consumables("<html>changed</html>"), {"list": [], "notes": [], "named": {}})

    def test_the_one_for_my_highest_stat(self):
        page = consumables("<p>Potions: [4 Reckless]</p>", "<p>Note: [4 Reckless] is only better than [5 Light’s Potential] if your highest secondary stat is either Crit or Mastery. "
                           "If haste is your highest secondary stat, use [5 Light’s Potential] instead.</p>")
        picked = lambda stat: a.by_stat(a.read_consumables(page), stat)["list"][0]["items"][0]["id"]                    # noqa: E731
        self.assertEqual([picked(s) for s in ("Haste", "Mastery", "Critical Strike", "")], [5, 4, 4, 4])


class Advice(unittest.TestCase):
    def told(self, items, wanted, best=None, stats=None, mode="mm", tier=None):
        best = best or {}
        rows = a.check(items, wanted, best.get("gems", {}))
        return a.steps(rows, stats or {}, best, tier or {"wanted": "", "have": 0, "lack": []}, mode)

    def test_enchant(self):
        w = want("Chest", ("Robe", 1, 50, ""), enchants=[("Enchant Chest - Mark", 47), ("Enchant Chest - Rare", 2)])
        self.assertIn("no enchantment", self.told([item("chest", 1)], w)[0]["title"])
        self.assertEqual(self.told([item("chest", 1, enchant_name="Mark")], w), [])
        self.assertIn("change", self.told([item("chest", 1, enchant_name="Rare")], w)[0]["title"])
        few = want("Chest", ("Robe", 1, 50, ""), enchants=[("Enchant Chest - Mark", 12)])
        self.assertEqual(self.told([item("chest", 1)], few), [])

    def test_two_rings_two_goals(self):
        w = want("Rings", ("Best", 10, 47, ""), ("Second", 11, 28, ""), ("Rare", 12, 3, ""))
        got = [s["title"] for s in self.told([item("leftFinger", 1), item("rightFinger", 2)], w) if s["kind"] == "item"]
        self.assertEqual(got, ["Ring 1: look for Best", "Ring 2: look for Second"])
        self.assertEqual([s["title"] for s in self.told([item("leftFinger", 10), item("rightFinger", 2)], w)], ["Ring 2: look for Second"])

    def test_no_upgrade_for_a_piece_to_be_replaced(self):
        w = want("Neck", ("Best", 10, 47, ""))
        self.assertEqual([s["kind"] for s in self.told([item("neck", 1, track=["Myth", 2, 6])], w)], ["item"])
        self.assertEqual([s["kind"] for s in self.told([item("neck", 10, track=["Myth", 2, 6])], w)], ["upgrade"])

    def test_guides_written_in_lines(self):
        link = lambda n, x: f'<a href="https://www.wowhead.com/item={n}/x">{x}</a>'                                  # noqa: E731
        stats = f'<div id="enchants"><h2>Enchants</h2></div><p><b>Boots: {link(1, "Dexterity")}</b></p> <p><strong>Weapon:</strong> {link(2, "Rite")} or {link(3, "Acuity")}</p><div class="guide-section-title" id="gems"><h2>Gems</h2></div>'
        gear = f'<h3>Overall Best in Slot Gear for Me</h3><p>Note.</p><table><tr><td>Head</td><td>{link(4, "Helm")}</td><td>Boss</td></tr></table>'
        got = a.read_method(stats, gear, "", "")
        self.assertEqual({k: [i["name"] for i in v["best"] + v["other"]] for k, v in got["enchants"].items()}, {"Feet": ["Dexterity"], "Main Hand": ["Rite", "Acuity"]})
        self.assertEqual([r["name"] for r in got["lists"]["all"]], ["Helm"])

    def test_which_mode_a_build_is_for(self):
        for name, want_ in (("Templar Single Target (Raid)", ["raid"]), ("Herald (Raid Cleave & Mythic+)", ["raid", "mm"]), ("Slayer - AoE / Mythic+", ["mm"]),
                            ("Flameshaper ST", ["raid"]), ("Trickster M+", ["mm"]), ("Wildstalker", ["raid", "mm"])):
            self.assertEqual(a.build_for(name), want_)

    def test_tooltip_lines(self):
        tip = ('<table><tr><td><!--n--><b class="q4">Helm</b><br><span class="q">Item Level <!--ilvl-->321</span><table><tr><td>Head</td><th><span class="q1">Plate</span></th></tr></table>'
               '<span class="q2">+58 Haste &amp; more</span><div class="whtt-sellprice">Sell Price: <span class="moneygold">4</span></div>Requires Level 90<br>Radiance (0/5)</td></tr></table>')
        got = a.tip_lines(tip)
        self.assertEqual([(a.flat(x["left"]), a.flat(x["right"])) for x in got], [("Helm", ""), ("Item Level 321", ""), ("Head", "Plate"), ("+58 Haste & more", ""), ("Requires Level 90", ""), ("Radiance", "")])
        self.assertEqual(got[0]["left"], '<font color="#a335ee"><b>Helm</b></font>')
        self.assertIn("&amp;", got[3]["left"])

    def test_abilities(self):
        page = ('<div class="vi-box popup-panel epic"> <h4 class="h2"> <img alt="" src="u.jpg"> Judgment </h4> <p class="default-color indent">Judges the <b>target</b>.</p>'
                '<dl><dt> Cast Time </dt> <dd>Instant</dd><dt> Range </dt> <dd>30 yd range</dd><dt> Top Users </dt> <dd>x</dd></dl>')
        self.assertEqual(a.read_abilities(page), {"Judgment": {"icon": "u.jpg", "how": "Instant · 30 yd range", "text": "Judges the target."}})

    def test_rankings(self):
        page = '<h2>Role</h2><a class="vi-box ranking-spec-item" href="/x"><p>1</p><h2 class="normal-text">Arms Warrior</h2></a>'
        self.assertEqual(a.read_meta(page), ["Arms Warrior"])

    def test_item_by_name(self):
        answer = ('{"results": [{"type": 6, "id": 1, "name": "Lining"}, {"type": 3, "id": 2, "name": "Lining", "popularity": 0},'
                  ' {"type": 3, "id": 3, "name": "Lining", "popularity": 1}, {"type": 3, "id": 4, "name": "Lining Kit", "popularity": 9}]}')
        self.assertEqual((a.read_item(answer, "lining"), a.read_item(answer, "Nothing")), (3, 0))
        rows = [{"name": "Lining", "id": 0}, {"name": "Kept", "id": 7}]
        a.identify(rows, lambda url: answer)
        self.assertEqual([r["id"] for r in rows], [3, 7])

    def test_item_search_stops_when_refused(self):
        asked = []

        def refused(url):
            asked.append(url)
            raise urllib.error.HTTPError(url, 403, "Forbidden", None, None)

        a.identify([{"name": "One", "id": 0}, {"name": "Two", "id": 0}], refused)
        self.assertEqual(len(asked), 1)

    def test_references(self):
        best, season = {"stats": {"Haste": {"rating": 900}}}, {"stats": {"Haste": 700}}
        self.assertEqual([(r["id"], r["stats"]) for r in a.references(best, season, "raid")], [("raid", {"Haste": 700}), ("mm", {"Haste": 900})])
        self.assertEqual([r["id"] for r in a.references(best, {}, "raid")], ["mm"])            # the simulator is not on this machine
        self.assertEqual([r["id"] for r in a.references(best, season, "2v2")], ["2v2"])

    def test_gems_and_stats(self):
        best = {"gems": {"Eversong Diamond": [{"name": "Diamond", "id": 5, "count": 47}], "Prismatic": [{"name": "Peridot", "id": 6, "count": 179}]},
                "stats": {"Mastery": {"rating": 1200}, "Haste": {"rating": 800}}}
        worn = [item("neck", 10, gem_items=[{"id": 7, "name": "Old", "icon": ""}])]
        got = self.told(worn, want("Neck", ("Best", 10, 47, "")), best, {"Mastery": 300, "Haste": 1300})
        self.assertEqual([s["title"] for s in got], ["The unique gem is missing (Eversong Diamond)", "Change the gems", "Too little Mastery, too much Haste"])
        self.assertIn("Mythic+", self.told(worn, {}, best, {"Mastery": 300, "Haste": 1300}, mode="raid")[-1]["why"] + str(self.told(worn, want("Neck", ("Best", 10, 47, "")), best, {"Mastery": 300, "Haste": 1300}, mode="raid")))

    def test_tier(self):
        best = {"slots": {n: [{"id": i, "count": 48, "tag": "Set"}] for i, n in enumerate(("Head", "Chest", "Hands", "Legs"), 1)}}
        on = [item("head", 1, set="S"), item("chest", 2, set="S"), item("shoulder", 77, set="S"), item("leg", 50)]
        self.assertEqual(a.tier_of(on, best), {"wanted": "S", "have": 3, "lack": ["Hands", "Legs"]})
        self.assertEqual(a.tier_of(on, {})["wanted"], "")

    def test_raid_keeps_what_the_best_wear(self):
        best = {"slots": {"Legs": [{"name": "Tier Legs", "id": 1, "icon": "i", "count": 47, "tag": "Set"}]}, "enchants": {}}
        guide = {"lists": {"raid": [{"slot": "Legs", "name": "Raid Legs", "id": 2, "source": "Boss"}]}, "enchants": {}}
        legs = a.merged(best, guide, "raid")["Legs"]["items"]
        self.assertEqual([i["name"] for i in legs], ["Raid Legs", "Tier Legs"])
        self.assertEqual(self.told([item("leg", 1)], a.merged(best, guide, "raid"), mode="raid"), [])

    def test_kinds_and_level(self):
        self.assertEqual(a.kind_of([{"name": "Venomous Gladiator's Cape"}] * 4), "pvp")
        self.assertEqual(a.kind_of([{"name": "Cape"}] * 9), "pve")
        self.assertEqual(a.level([item("head", 1), item("weapon", 2, ilvl=330)]), 320)

    def test_talents(self):
        best = {"talents": {"Ret": [{"name": "Must", "icon": "", "count": 50}, {"name": "Odd", "icon": "", "count": 1}]}, "hero": {"Sun": 50, "Templar": 0}}
        spec = {"loadouts": [{"classTalents": [{"name": "Odd"}], "heroTalentTree": {"name": "Templar"}}, {"classTalents": [], "heroTalentTree": {"name": "sun"}}]}
        got = a.compare_talents(spec, best)
        self.assertEqual((got["hero"], got["mine"]["n"], [t["name"] for t in got["mine"]["lack"]]), ("Sun", 2, ["Must"]))
        self.assertNotIn("mine", a.compare_talents(None, {}))


class Raiders(unittest.TestCase):
    def test_their_count_comes_before_the_guide(self):
        item = lambda n, c: {"name": f"I{n}", "id": n, "icon": "", "count": c, "tag": ""}                            # noqa: E731
        best = {"slots": {"Back": [item(1, 43), item(2, 1)]}}
        guide = {"lists": {"raid": [{"slot": "Back", "name": "I2", "id": 2, "source": "Boss"}]}}
        first = lambda b: a.merged(b, guide, "raid")["Back"]["items"][0]["id"]                                     # noqa: E731
        self.assertEqual((first(best), first({**best, "raiders": True})), (2, 1))


if __name__ == "__main__":
    unittest.main()
