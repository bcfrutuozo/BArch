import shutil
import subprocess
import sys
import unittest
from pathlib import Path

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE.parent))
import wow_collection as wc  # noqa: E402
import wow_sim  # noqa: E402

NOW = 1000


def person(**k):
    return {"level": 90, "class": "PALADIN", "faction": "Alliance", "at": 900, "reset": 2000, **k}


def account(**people):
    icc = "|cFFFFD200Drop: |rThe Lich King|n|cFFFFD200Zone: |rIcecrown Citadel|n|cFFFFD200Difficulty: |r25 Player (Heroic)"
    return {"at": 5, "mountsHave": 3, "instances": [{"name": "Icecrown Citadel", "raid": True, "tier": 1}, {"name": "New Raid", "raid": True, "tier": 9}],
            "mounts": [{"id": 1, "spell": 11, "name": "Invincible", "kind": 1, "source": icc}, {"id": 2, "name": "Newest", "kind": 1, "source": "Drop: Somebody|nZone: New Raid"},
                       {"id": 3, "name": "Horde's", "kind": 1, "faction": 0, "source": icc}, {"id": 4, "name": "Bought", "kind": 3, "source": "Vendor: Mei|nZone: Here|nCost: 5"},
                       {"id": 5, "name": "Store", "kind": 10, "source": "In-Game Shop"}],
            "characters": {f"Realm/{k}": v for k, v in people.items()}}


class Lua(unittest.TestCase):
    def test_reads_what_the_game_writes(self):
        text = '\nA = {\n["x"] = {\n"one", -- [1]\n{\n["n"] = -1.5,\n}, -- [2]\n},\n["q"] = "a \\"b\\" \\\\ c\\nd",\n[5] = true,\n}\nB = nil\nC = {\n}\n'
        self.assertEqual(wc.read_lua(text), {"A": {"x": ["one", {"n": -1.5}], "q": 'a "b" \\ c\nd', 5: True}, "B": None, "C": []})
        with self.assertRaises(ValueError):
            wc.read_lua("A = {\n[\"x\"] = 1,")

    @unittest.skipUnless(shutil.which("luajit"), "no luajit")
    def test_the_addon_run_outside_the_game(self):
        text = subprocess.run(["luajit", str(HERE / "wow_export_stub.lua"), str(HERE.parent / "wow_addon/BArchExport/Collection.lua")], capture_output=True, text=True, check=True).stdout
        text = text[text.index("BArchCollectionDB"):]
        got = wc.read_lua(text)
        self.assertTrue(got["LoggedCombat"])
        d = got["BArchCollectionDB"]
        self.assertEqual([m["id"] for m in d["mounts"]], [1, 2, 4])                       # 3 is hidden, the rest collected
        self.assertEqual((d["mountsHave"], [a["id"] for a in d["achievements"]]), (196, [1]))
        self.assertIn("changed by a patch", d["errors"]["currencies"])                     # one part failing leaves the others
        c = d["characters"]["Area 52/Tester"]
        self.assertEqual((c["key"], c["done"], [l["name"] for l in c["lockouts"]]), ({"level": 12, "name": "Some Dungeon"}, ["Weekly thing"], ["Icecrown Citadel", "Big Boss"]))
        self.assertEqual(wow_sim.exports(text), {})                                        # the simulation's file is the same one
        t = wc.told(d, 1000001)
        self.assertEqual(t["places"][0]["mounts"][0]["done"], ["Tester (25 Player (Heroic))"])
        self.assertEqual((t["characters"][0]["open"], t["characters"][0]["nearest"][0]["left"]), (1, 2))


class Collection(unittest.TestCase):
    def test_who_can_still_try(self):
        done = [{"name": "Icecrown Citadel", "reset": 1500, "level": "25 Player (Heroic)", "bosses": 12, "dead": ["The Lich King"], "raid": True}]
        other = [{"name": "Icecrown Citadel", "reset": 1500, "level": "25 Player", "bosses": 12, "dead": ["Lord Marrowgar"], "raid": True}]
        d = account(Did=person(lockouts=done), Began=person(lockouts=other), Free=person(), Small=person(level=20))
        places = wc.farm(d, NOW)["places"]
        self.assertEqual([p["name"] for p in places], ["Icecrown Citadel", "New Raid"])        # the season's raid last
        inv = places[0]["mounts"]
        self.assertEqual((len(inv), inv[0]["open"], inv[0]["done"]), (1, ["Began", "Free"], ["Did (25 Player (Heroic))"]))
        self.assertEqual(wc.farm(d, 1600)["places"][0]["mounts"][0]["done"], [])               # the lockout is over
        self.assertEqual([(o["source"], o["mounts"][0]["how"], o["mounts"][0]["cost"]) for o in wc.farm(d, NOW)["others"]], [("Vendor", "Vendor: Mei, Zone: Here", "5")])

    def test_another_difficulty_does_not_count(self):
        c = {"lockouts": [{"name": "New Raid", "reset": 1500, "difficulty": 15, "level": "Heroic", "bosses": 8, "dead": ["Somebody"]}]}
        self.assertEqual([wc.locked(c, "New Raid", "Somebody", NOW, note) for note in ("Mythic", "Heroic", "")], [[], ["Heroic"], ["Heroic"]])

    def test_nearly_done(self):
        rows = wc.nearly({"achievements": [{"id": 1, "progress": 0.8, "missing": []}, {"id": 2, "progress": 0.75, "reward": "Mount: X"}, {"id": 3, "progress": 0.999}]})
        self.assertEqual([(r["id"], r["percent"]) for r in rows], [(3, 99), (2, 75), (1, 80)])


class Week(unittest.TestCase):
    VAULT = [{"type": 3, "threshold": t, "progress": 3, "ilvl": 700} for t in (2, 4, 6)] + [{"type": 1, "threshold": t, "progress": 0} for t in (1, 4, 8)]

    def test_the_vault(self):
        w = wc.week("Realm/A", person(vault=self.VAULT, quests=[{"name": "Q", "ready": True, "todo": []}]), NOW)
        self.assertEqual((w["open"], w["slots"], w["waiting"], w["nearest"][0]), (1, 6, False, {"row": "Raids", "left": 1, "need": 4}))
        self.assertEqual(wc.left(w), "A: 1 of 6 vault rewards, 1 more in Raids opens another; 1 weekly quest to hand in")

    def test_after_the_reset(self):
        w = wc.week("Realm/A", person(vault=self.VAULT, reset=500, key={"level": 3}, quests=[{"name": "Q"}]), NOW)
        self.assertEqual((w["old"], w["open"], w["waiting"], w["key"], w["quests"]), (True, 0, True, None, []))
        self.assertTrue(wc.left(w).startswith("A: last week's vault is not opened"))

    def test_only_the_highest_level(self):
        self.assertEqual([w["name"] for w in wc.weeks(account(A=person(), B=person(level=80)), NOW)], ["A"])

    def test_the_notice(self):
        d = account(A=person(vault=self.VAULT, reset=2000), Gone=person(vault=self.VAULT, reset=500))
        self.assertIsNone(wc.notice(d, NOW, 900))
        self.assertEqual(wc.notice(d, NOW, 1100), {"reset": 2000, "text": "A: 1 of 6 vault rewards, 1 more in Raids opens another"})
        self.assertEqual(wc.next_reset(d, 2000), 2000 + 7 * 86400)
        self.assertIsNone(wc.notice({}, NOW, 1100))

    def test_nothing_yet(self):
        self.assertEqual(wc.told({}, NOW), {"ok": True, "ready": False})


if __name__ == "__main__":
    unittest.main()
