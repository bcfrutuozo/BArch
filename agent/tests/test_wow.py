import sys
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
import wow  # noqa: E402

ME, OTHER, BOSS, PET = "Player-1-ME", "Player-1-OTHER", "Creature-0-1", "Pet-0-1"
F = {ME: "0x511", OTHER: "0x514", BOSS: "0x10a48", PET: "0x1114"}


def line(at, *f):
    return f"12/22/2026 20:{30 + int(at) // 60:02d}:{at % 60:06.3f}-3  " + ",".join(str(x) for x in f) + "\r\n"


def hit(at, src, dst, spell, amount, hp=50, kind="SPELL_DAMAGE"):
    f = [kind, src, src, F[src], "0x0", dst, "Boss" if dst == BOSS else dst, F[dst], "0x0", 1, spell, "0x1", dst, "0", hp, 100]
    return line(at, *f, *["0"] * (31 - len(f)), amount, amount)


def cast(at, who, spell, own="0000"):
    return line(at, "SPELL_CAST_SUCCESS", who, who, F[who], "0x0", "0", "nil", "0x0", "0x0", 1, spell, "0x1", who, own)


def power(at, spell, got, lost):
    return line(at, "SPELL_ENERGIZE", ME, ME, F[ME], "0x0", ME, ME, F[ME], "0x0", 1, spell, "0x2", f"{got}.0", f"{lost}.0", 9, 5)


def aura(at, spell, on=True):
    return line(at, "SPELL_AURA_APPLIED" if on else "SPELL_AURA_REMOVED", ME, ME, F[ME], "0x0", ME, ME, F[ME], "0x0", 1, spell, "0x2", "BUFF")


def fight(*body, length=100, kill=0, begin=0):
    return [line(begin, "ENCOUNTER_START", 1, "Boss", 15, 20, 3004),
            line(begin, "COMBATANT_INFO", OTHER, 0, "1c01", 2, 3), line(begin, "COMBATANT_INFO", ME, 0, 77, 2, 3),
            *body, line(begin + length, "ENCOUNTER_END", 1, "Boss", 15, 20, kill, length * 1000)]


def read(lines, reader=None):
    reader = reader or wow.Reader()
    return [e for e in map(reader.feed, lines) if e]


class Fight(unittest.TestCase):
    def only(self, *body, **k):
        return read(fight(*body, **k))[-1]["fight"]

    def test_who_i_am_and_pets(self):
        f = self.only(cast(1, PET, "Claw", OTHER), hit(2, ME, BOSS, "Judgment", 900), hit(3, OTHER, BOSS, "Shot", 500),
                      hit(4, PET, BOSS, "Claw", 600, hp=37))
        self.assertEqual((f["dps"], f["rank"], f["players"], f["boss_hp"], f["kill"]), (9, 2, 2, 37, False))
        self.assertEqual(f["top"], [{"name": "Judgment", "pct": 100}])

    def test_holy_power_cooldowns_pauses(self):
        f = self.only(hit(1, ME, BOSS, "Judgment", 1), power(1, "Judgment", 1, 0), power(2, "Wake of Ashes", 0, 3),
                      cast(5, ME, "Avenging Wrath"), cast(6, ME, "Crusading Strikes"), cast(12, ME, "Judgment"))
        self.assertEqual((f["holy_power"]["pct"], f["holy_power"]["by"]), (75, {"Wake of Ashes": 3}))
        self.assertEqual(f["cooldowns"], [{"name": "Avenging Wrath", "used": 1, "max": 2}])
        self.assertIn({"at": 5.0, "s": 7.0}, f["pauses"])

    def test_death_and_defensive(self):
        dead = line(20, "UNIT_DIED", "0", "nil", "0x8", "0x8", ME, "Me-Realm", F[ME], "0x0", 0)
        body = [hit(1, ME, BOSS, "Judgment", 1), hit(19, BOSS, ME, "Smash", 70, hp=10), hit(5, BOSS, ME, "Old", 90)]
        f = self.only(*body, dead)
        self.assertEqual(f["my_death"]["hits"], [{"name": "Smash", "amount": 70}])
        self.assertIn("no defensive", f["tips"][0])
        f = self.only(*body, aura(18, "Divine Protection"), dead)
        self.assertTrue(f["my_death"]["covered"])
        feigned = line(20, "UNIT_DIED", "0", "nil", "0x8", "0x8", OTHER, "Hunter", F[OTHER], "0x0", 1)
        self.assertEqual(self.only(body[0], feigned)["dead"], 0)

    def test_tries_and_resets(self):
        reader = wow.Reader()
        a = read(fight(hit(1, ME, BOSS, "Judgment", 1)), reader)[-1]["fight"]
        self.assertEqual(read(fight(length=5, begin=150), reader)[-1], {"type": "reset"})
        b = read(fight(hit(301, ME, BOSS, "Judgment", 1), length=60, kill=1, begin=300), reader)[-1]["fight"]
        self.assertEqual((a["try"], a["before"], b["try"], b["before"]["seconds"], b["kill"]), (1, None, 2, 100, True))

    def test_the_history_given_is_the_one_filled(self):
        mine = []
        read(fight(hit(1, ME, BOSS, "Judgment", 1)), wow.Reader(mine))
        self.assertEqual(len(mine), 1)

    def test_combat_potions(self):
        used = lambda spell: self.only(hit(1, ME, BOSS, "Judgment", 1), cast(3, ME, spell))["potion"]                # noqa: E731
        self.assertEqual([used(s) for s in ("Light's Potential", "Potion of Recklessness", "Draught of Rampant Abandon", "Liquid Luster",
                                            "Concentrated Silvermoon Health Potion", "Lightfused Mana Potion")], [True] * 4 + [False] * 2)

    def test_broken_lines(self):
        self.assertEqual(read(["", "x\n", "12/22/2026 20:30:00.000-3  \n", *fight()[:1]])[-1]["type"], "start")


if __name__ == "__main__":
    unittest.main()
