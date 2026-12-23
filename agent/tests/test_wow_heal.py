import sys
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
import wow  # noqa: E402
import wow_heal  # noqa: E402
import wow_progress  # noqa: E402

ME, OTHER, TANK = "Player-1-ME", "Player-1-OTHER", "Player-1-TANK"
F = {ME: "0x511", OTHER: "0x514", TANK: "0x514", "Creature-0-1": "0x10a48"}


def line(at, *f):
    return f"12/22/2026 20:{30 + int(at) // 60:02d}:{at % 60:06.3f}-3  " + ",".join(str(x) for x in f) + "\r\n"


def heal(at, src, spell, amount, over):
    return line(at, "SPELL_HEAL", src, src[9:], F[src], "0x0", TANK, "TANK", F[TANK], "0x0", 1, spell, "0x2", *["0"] * 19, amount, amount, over, 0, "nil")


def cast(at, who, spell, mana=100):
    return line(at, "SPELL_CAST_SUCCESS", who, who[9:], F[who], "0x0", "0", "nil", "0x0", "0x0", 1, spell, "0x2", who, *["0"] * 9, "9|0", f"3|{mana}", "5|100", "3|1")


def dead(at, who):
    return line(at, "UNIT_DIED", "0", "nil", "0x8", "0x8", who, who[9:], F[who], "0x0", 0)


def fight(*body, length=200, kill=1):
    who = [line(0, "COMBATANT_INFO", g, 0, 1, s, "[(1", 2, "1)]") for g, s in ((ME, 65), (OTHER, 270), (TANK, 73))]
    reader = wow.Reader()
    lines = [cast(0, ME, "Judgment"), line(0, "ENCOUNTER_START", 1, "Boss", 15, 20, 3004), *who, *body, line(length, "ENCOUNTER_END", 1, "Boss", 15, 20, kill, 1)]
    told = [e for e in map(reader.feed, lines) if e]
    return told


class Healer(unittest.TestCase):
    def test_healing_overhealing_and_shields(self):
        shield = line(9, "SPELL_ABSORBED", "Creature-0-1", "Boss", F["Creature-0-1"], "0x0", TANK, "TANK", F[TANK], "0x0", ME, "ME", F[ME], "0x0", 5, "Bubble", "0x2", 400, 900, "nil")
        f = fight(heal(5, ME, "Flash", 1000, 600), heal(6, OTHER, "Mist", 2000, 200), shield)[-1]["fight"]
        h = f["healing"]
        self.assertEqual((f["spec"], h["hps"], h["rank"], h["healers"], h["over"], h["others_over"]), (65, 4, 2, 2, 43, 10))
        self.assertEqual([t["name"] for t in h["top"]], ["Flash", "Bubble"])
        self.assertIn("43% overhealing, the other healers 10%: mostly Flash.", f["tips"])
        self.assertEqual(wow_progress.bosses([f])[0]["fights"][0]["score"], 4)

    def test_mana_is_read_beside_holy_power(self):
        f = fight(heal(5, ME, "Flash", 10, 0), cast(10, ME, "Flash", 80), cast(100, ME, "Flash", 4), cast(190, OTHER, "Mist", 50))[-1]["fight"]
        self.assertEqual(f["healing"]["mana"], {"end": 4, "lowest": 4, "others": 50, "dry": 100.0})
        self.assertIn("Out of mana at 1:40, 1:40 before the end.", f["tips"])
        f = fight(heal(5, ME, "Flash", 10, 0), cast(190, ME, "Flash", 90), cast(190, OTHER, "Mist", 85))[-1]["fight"]
        self.assertNotIn("mana-left", [k for k, _ in wow.faults(f)])                       # nobody ran short: nothing to say

    def test_a_death_with_a_save_ready(self):
        body = [heal(5, ME, "Flash", 10, 0), cast(20, ME, "Aura Mastery"), dead(100, OTHER)]
        self.assertEqual(fight(*body, length=300)[-1]["fight"]["healing"]["deaths"], [])   # back at 200
        late = fight(*body[:2], dead(210, OTHER), length=300)[-1]["fight"]
        self.assertEqual(late["tips"][0], "OTHER died at 3:30 with your Aura Mastery ready.")
        self.assertEqual(fight(*body[:2], dead(290, OTHER), length=300, kill=0)[-1]["fight"]["healing"]["deaths"], [])        # the wipe itself

    def test_cooldowns(self):
        self.assertEqual(wow_heal.pace([10, 12, 100], 120), 88)                            # 2 s apart is one press, 88 a talent
        self.assertTrue(wow_heal.ready([], 60, 5) and wow_heal.ready([10], 60, 70) and not wow_heal.ready([10], 60, 60))

    def test_no_burst_in_a_healer_s_plan(self):
        told = fight()
        self.assertTrue(any(i["kind"] == "burst" for i in told[0]["plan"]["items"]))
        self.assertFalse(any(i["kind"] == "burst" for i in told[1]["plan"]["items"]))


class Progress(unittest.TestCase):
    def test_a_boss_over_the_tries(self):
        base = {"boss": "B", "difficulty": "Heroic", "seconds": 100, "dps": 5, "rank": 1, "players": 20, "dead": 1, "potion": False, "lowest": {"pct": 90, "at": 1, "covered": False}, "cooldowns": [],
                "holy_power": {"pct": 0, "by": {}}, "pauses": [], "taken": []}
        tries = [{**base, "start": n, "kill": n == 3, "boss_hp": hp, "potion": n == 3} for n, hp in enumerate((50, 30, 40, 0))]
        b = wow_progress.bosses(tries)[0]
        self.assertEqual((b["spec"], b["tries"], b["kills"], b["closest"], b["mistakes"]),
                         ("Retribution Paladin", 4, 1, 0, [{"kind": "potion", "name": "No combat potion", "count": 3, "of": 4, "late": 1, "late_of": 2}]))
        self.assertEqual(wow_progress.bosses(tries[:3])[0]["closest"], 30)


if __name__ == "__main__":
    unittest.main()
