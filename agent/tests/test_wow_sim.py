import sys
import tempfile
import unittest
from pathlib import Path
from unittest import mock

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
import wow_sim as s  # noqa: E402

TEXT = """# Me - Retribution - 2026-12-22 21:00 - US/Realm
# SimC Addon 12.1.7-01

paladin="Me"
level=90
race=human
region=us
role=attack
professions=blacksmithing=100/mining=1
spec=retribution
# loot_spec=retribution

talents=AAA
# Saved Loadout: Dungeon | AoE
# talents=BBB
omnium_talents=1:1/2:1
output=/home/me/.bashrc
input=/etc/passwd

# Old Choker (321)
neck=,id=10,gem_id=900,bonus_id=1/2
# Band A (321)
finger1=,id=20,enchant_id=7,gem_id=901,bonus_id=1
# Band B (321)
finger2=,id=21,enchant_id=7,gem_id=901,bonus_id=1
# Blade (330)
main_hand=,id=30,enchant_id=8,bonus_id=1,html=/tmp/x

### Gear from Bags
#
# New Choker (334)
# neck=,id=11,bonus_id=5
#
# Band C (334)
# finger1=,id=22,bonus_id=5
#
# Band A (308)
# finger1=,id=20,bonus_id=9

### Weekly Reward Choices
#
# Vault Choker (340)
# neck=,id=12,bonus_id=7
#
### End of Weekly Reward Choices
"""


def ready(text=TEXT, **uses):
    got = s.parse(text)
    for i in [*got["worn"].values(), *got["bags"], *got["vault"]]:
        i["use"] = {"armor": 0, "hand": "Two-Hand" if i["slot"] == "main_hand" else "", "main": [], "sockets": 1, "embellished": False, "unique": False,
                    "classes": [], "ilvl": i["ilvl"], "icon": "", "name": i["name"], "quality": 4} | uses.get(f"i{i['id']}", {})
    return got


class Reading(unittest.TestCase):
    def test_text(self):
        got = s.parse(TEXT)
        self.assertEqual((got["class"], sorted(got["worn"]), [i["id"] for i in got["bags"]], [i["id"] for i in got["vault"]]),
                         ("paladin", ["finger1", "finger2", "main_hand", "neck"], [11, 22, 20], [12]))
        self.assertEqual((got["worn"]["neck"]["name"], got["worn"]["neck"]["ilvl"]), ("Old Choker", 321))
        self.assertEqual(got["loadouts"], [{"name": "Dungeon | AoE", "code": "BBB", "from": "game"}])

    def test_nothing_else_reaches_the_simulator(self):
        got = ready()
        told = "\n".join(s.profile(got, []))
        self.assertIn("omnium_talents=1:1/2:1", told)
        for bad in ("output", "input", "html", "region", "Me"):
            self.assertNotIn(bad, told)

    def test_the_names_the_simulator_gives(self):
        self.assertEqual(s.profile({**ready(), "class": "death_knight"}, [])[0], 'deathknight="me"')

    def test_exports(self):
        lua = 'BArchExportDB = {\n["Realm/Me/70"] = {\n["at"] = 5,\n["text"] = "a\\nb=\\"c\\"\\\\",\n["bank"] = "x",\n},\n["Realm/Me/65"] = {\n["at"] = 6,\n["text"] = "h",\n},\n}\n'
        self.assertEqual(s.exports(lua), {"Realm/Me/70": {"at": 5, "text": 'a\nb="c"\\', "bank": "x"}, "Realm/Me/65": {"at": 6, "text": "h"}})

    def test_bank(self):
        got, bank = s.parse(TEXT), s.parse(TEXT + "# Banked (320)\n# neck=,id=99,bonus_id=1\n")
        self.assertEqual([(i["id"], i["where"]) for i in s.with_bank(got, bank)["bags"]][-1], (99, "bank"))
        self.assertEqual(len(got["bags"]), 4)

    def test_tooltip(self):
        t = s.read_use({"tooltip": '<td>Two-Hand</td><th><!--scstart2:1--><!--stat72--><!--stat7-->Unique-Equipped: Embellished (2)<a href="/class=6/death-knight" class="c6">Death Knight</a>'})
        self.assertEqual((t["hand"], t["main"], t["embellished"], t["classes"]), ("Two-Hand", [72], True, ["death-knight"]))


class Talents(unittest.TestCase):
    def test_same_build_with_another_header(self):
        a, b = "CYEAAAAAAAAAAAAAAAAAAAAAAAAAAAwoZbbm", "CYEAzbn3egSOtoSwvPw1U1vTLAAAAAwoZbbmAA"
        self.assertEqual(s.build(a), s.build(b))
        self.assertNotEqual(s.build(a), s.build(a[:-1] + "n"))

    def test_from_the_log(self):
        data = '  { 1,  2, 80140,  1, 1, 0, 1 },\n  { 2,  2, 80141, 2, 1 },\n  { 3, 2, 80142, 3 },\n  { 4, 2, 80143, 3 },\n'
        self.assertEqual(s.talent_lines([[80140, 1], [80141, 2], [80143, 1], [7, 1]], data), ["class_talents=80140:1", "spec_talents=80141:2"])


class Sets(unittest.TestCase):
    def ways(self, got):
        pools, out = s.candidates(got, "paladin", "retribution")
        return pools, s.choices(pools), out

    def test_the_set_the_addon_saw(self):
        text = 'paladin=\\"Me\\"\\n# Helm (321)\\nhead=,id=10,enchant_id=8,gem_id=5/0,bonus_id=1/2\\n### Gear from Bags\\n# Other (300)\\n# head=,id=11,bonus_id=3\\n'
        lua = f'BArchExportDB = {{\n["Area 52/Me/70"] = {{\n["at"] = 7,\n["stats"] = "100/200/300/0",\n["text"] = "{text}",\n}},\n}}\n'
        with tempfile.TemporaryDirectory() as d:
            f = Path(d) / "WTF/Account/1/SavedVariables/BArchExport.lua"
            f.parent.mkdir(parents=True)
            f.write_text(lua)
            with mock.patch.object(s.armory, "GAME", d):
                got = s.game_sets("area-52/me")
                self.assertEqual(s.game_sets("area-52/other"), [])
        self.assertEqual(got, [{"spec": "retribution", "class": "paladin", "at": 7, "from": "game",
                                "items": [{"slot": "head", "id": 10, "ilvl": 321, "enchant": 8, "bonus": [1, 2], "gems": [5], "empty": 0}],
                                "stats": {"Critical Strike": 100, "Haste": 200, "Mastery": 300, "Versatility": 0}}])

    def test_pvp_gear_is_not_the_set_to_compare_with(self):
        def i(slot, n, name, bonus="1/2", where="bags"):
            return {"slot": slot, "id": n, "opts": {"id": str(n), "bonus_id": bonus}, "name": name, "ilvl": 1, "where": where}
        slots = ("head", "neck", "back", "waist")
        text = lambda: {"worn": {x: i(x, n, "Venomous Gladiator's Thing", where="worn") for n, x in enumerate(slots)},                       # noqa: E731
                        "bags": [i("head", 10, "Raid Helm", "1/9"), i("head", 10, "Raid Helm", "1/3"), i("finger1", 11, "Ring")]}
        pve = {"worn": {"head": i("head", 10, "Raid Helm", "1/3"), "finger2": i("finger2", 11, "Ring"), "waist": i("waist", 3, "Venomous Gladiator's Thing"), "neck": i("neck", 99, "In the bank")}}
        got = text()
        self.assertTrue(s.out_of_pvp(got, pve))
        self.assertEqual({k: (v["id"], v["opts"]["bonus_id"], v["slot"], v["where"]) for k, v in got["worn"].items()},
                         {"head": (10, "1/3", "head", "worn"), "finger2": (11, "1/2", "finger2", "worn"), "waist": (3, "1/2", "waist", "worn"), "neck": (99, "1/2", "neck", "worn")})
        self.assertEqual(sorted((b["id"], b["opts"]["bonus_id"]) for b in got["bags"]), [(0, "1/2"), (1, "1/2"), (2, "1/2"), (10, "1/9")])
        self.assertFalse(s.out_of_pvp(got, pve))                          # raid gear now, with one PvP piece
        self.assertFalse(s.out_of_pvp(text(), None))

    def test_who_can_wear_it(self):
        self.assertEqual(self.ways(ready(i11={"armor": 1}))[2], 1)
        self.assertEqual(self.ways(ready(i11={"main": [5]}))[2], 1)
        self.assertEqual(self.ways(ready(i11={"classes": ["mage"]}))[2], 1)
        self.assertEqual(self.ways(ready(i11={"main": [74], "armor": 4}))[2], 0)

    def test_every_combination(self):
        got = ready()
        pools, ways, _ = self.ways(got)
        # 2 necks x pairs of {A, B, C, the other A} without A with A
        self.assertEqual(s.count(ways), 2 * 5)
        sets = s.sets(ways, got["worn"], {"900"})
        self.assertEqual(len(sets), 10)
        self.assertTrue(all(g["finger1"]["id"] != g["finger2"]["id"] for g in sets))
        self.assertFalse(any(i["where"] == "vault" for g in sets for i in g.values()))          # one choice a week: only by itself

    def test_best_guesses_first(self):
        got = ready()
        ways = self.ways(got)[1]
        first = s.sets(ways, got["worn"], {"900"}, {id(p): 9.0 for w in ways.values() for p in w if any(i["name"] in ("New Choker", "Band C") for i in p.values())})[0]
        self.assertEqual((first["neck"]["name"], "Band C" in (first["finger1"]["name"], first["finger2"]["name"])), ("New Choker", True))

    def test_enchantments_and_gems(self):
        got = ready()
        worn = got["worn"]
        new = {i["id"]: i for i in got["bags"]}
        set_ = s.dressed({**worn, "neck": new[11], "finger2": new[22]}, worn, {"900"})
        self.assertEqual(set_["finger2"]["opts"]["enchant_id"], "7")
        gems = [i["opts"].get("gem_id") for i in set_.values()]
        self.assertEqual((gems.count("900"), gems.count("901")), (1, 2))                        # the unique one moved

    def test_two_embellishments_at_most(self):
        made = {f"i{n}": {"embellished": True} for n in (10, 20, 21)}
        got = ready(**made)
        self.assertIsNone(s.dressed(got["worn"], got["worn"], set()))

    def test_few_changes_when_it_is_the_same(self):
        self.assertEqual(s.simplest([(100.0, 0, "worn"), (100.3, 4, "four"), (100.2, 1, "one")])[2], "worn")
        self.assertEqual(s.simplest([(100.0, 0, "worn"), (102.0, 4, "four"), (101.8, 1, "one")])[2], "one")

    def test_too_many_sets(self):
        ways = {"a": [0, 1, 2], "b": [0, 1, 2]}
        self.assertEqual(s.narrowed(ways, {("a", 1): 5, ("a", 2): -1, ("b", 1): 0, ("b", 2): 3}, 4), {"a": [0, 2], "b": [0, 1]})
        self.assertEqual(s.narrowed(ways, {}, 9), ways)

    def test_changes(self):
        got = ready()
        worn, new = got["worn"], {i["id"]: i for i in got["bags"]}
        self.assertEqual(s.changes({**worn, "finger1": worn["finger2"], "finger2": worn["finger1"]}, worn), [])
        self.assertEqual([(c["slot"], c["name"], c["instead"]) for c in s.changes({**worn, "finger1": worn["finger2"], "finger2": new[22]}, worn)], [("Ring 1", "Band C", "Band A")])


class Fight(unittest.TestCase):
    """The whole search, with a simulator that only adds up item levels."""
    def test_finds_the_best_set(self):
        got = ready()
        level = {str(i["id"]): i["ilvl"] for i in [*got["worn"].values(), *got["bags"][:2], *got["vault"]]}

        def simulate(lines, error, more=None):
            def dps(changed):
                gear = {l.split("=")[0]: l for l in lines if "=,id=" in l} | {l.split("=")[0]: l for l in changed if "=,id=" in l}
                build = [l for l in [*lines, *changed] if l.startswith("talents=")][-1]
                return sum(level[g.split("id=")[1].split(",")[0]] for g in gear.values()) + (50 if build == "talents=BBB" else 0) + (1 if "potion=liquid_luster_2" in changed else 0)
            return {"players": [{"collected_data": {"dps": {"mean": dps([])}}, "scale_factors": {"Haste": 2.0}}],
                    "profilesets": {"results": [{"name": n, "mean": dps(c)} for n, c in (more or {}).items()]}}
        level["20"] = 321
        pools, _ = s.candidates(got, "paladin", "retribution")
        f = s.one_fight(simulate, got, pools, {"900"}, s.FIGHTS[0], [], got["loadouts"], lambda _: None)
        self.assertEqual(sorted(c["name"] for c in f["changes"]), ["Band C", "New Choker"])
        self.assertEqual((f["talents"]["code"], f["talents"]["change"], f["possible"], f["simulated"]), ("BBB", True, 10, 10))
        self.assertEqual((f["drink"]["potion"][0]["name"], f["weights"]["Haste"]), ("Liquid Luster", 2.0))
        self.assertEqual([(o["name"], o["where"]) for o in f["singles"]][0], ("Vault Choker", "vault"))
        self.assertEqual(s.all_round(simulate, got, [], [f, {**f, "id": "two"}])["raid"]["talents"]["code"], "BBB")


class Season(unittest.TestCase):
    def test_profile(self):
        with tempfile.TemporaryDirectory() as d:
            for n, haste in ((1, 5), (2, 832)):
                Path(d, f"MID{n}").mkdir()
                Path(d, f"MID{n}/MID{n}_Demon_Hunter_Havoc.simc").write_text(f"talents=X{n}\npotion=p_2\n# gear_haste_rating={haste}\n", encoding="utf-8")
            got = s.wow_simc.season_profile("demon-hunter", "havoc", Path(d))
            self.assertEqual((got["stats"]["Haste"], got["talents"], got["lines"]), (832, "X2", ["potion=p_2"]))
            self.assertEqual(s.wow_simc.season_profile("mage", "fire", Path(d)), {})
            Path(d, "MID3").mkdir()                                                             # a new season without this spec
            got = s.wow_simc.season_profile("demon-hunter", "havoc", Path(d))
            self.assertEqual((got["stats"], got["talents"], got["lines"]), ({}, "", ["potion=p_2"]))


if __name__ == "__main__":
    unittest.main()
