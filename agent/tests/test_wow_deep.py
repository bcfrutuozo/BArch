import sys
import tempfile
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
sys.path.insert(0, str(Path(__file__).resolve().parent))
import wow  # noqa: E402
import wow_deep  # noqa: E402
from test_wow_live import BOSS, ME, PET, START, TWO, WHO, end, heal, hit, info, line, swing, units  # noqa: E402

BEGAN = int(wow.parse(START)[0])


def deep(*lines):
    rows = [(*wow.parse(x), x) for x in (START, *WHO, *lines)]
    return wow_deep.deep(rows, BEGAN)


def player(f, guid):
    return next(p for p in f["players"] if p["id"] == guid)


def cast(at, who, spell, kind="SPELL_CAST_SUCCESS"):
    return line(at, kind, *units(who, BOSS if who != BOSS else ME), 1, spell, "0x2", *info(who))


def aura(at, on, src, dst, name, good="BUFF"):
    return line(at, "SPELL_AURA_" + ("APPLIED" if on else "REMOVED"), *units(src, dst), 1, name, "0x2", good)


class Deep(unittest.TestCase):
    def test_each_second_adds_up_to_the_total(self):
        f = deep(hit(1, ME, BOSS, "Judgment", 100, "1"), hit(1.5, ME, BOSS, "Judgment", 50), hit(9, ME, BOSS, "Judgment", 7), swing(12, PET, BOSS, 40, TWO), end(60))
        me = player(f, ME)["damage"]
        self.assertEqual(me["spells"][0]["v"], [1, 150, 2, 1, 9, 7, 1, 0])
        self.assertEqual((me["total"], me["others"]), (157, [{"name": "Boss", "v": [1, 150, 9, 7]}]))
        self.assertEqual([(s["name"], s["pet"], s["v"]) for s in player(f, TWO)["damage"]["spells"]], [("Melee", "1", [12, 40, 1, 0])])
        self.assertEqual(f["enemies"], [{"name": "Boss", "v": [1, 50, 9, 50]}])

    def test_healing_keeps_what_was_too_much(self):
        f = deep(heal(3, ME, TWO, "Flash", 100, 40), end(60))
        self.assertEqual(player(f, ME)["healing"]["spells"][0]["v"], [3, 60, 1, 0, 40])

    def test_casts_and_the_time_active(self):
        f = deep(cast(1, ME, "Judgment"), cast(2, ME, "Verdict"), cast(30, ME, "Judgment"), cast(5, BOSS, "Doom", "SPELL_CAST_START"), cast(7, BOSS, "Doom"), end(60))
        self.assertEqual(player(f, ME)["casts"], [{"name": "Judgment", "at": [1, 30]}, {"name": "Verdict", "at": [2]}])
        self.assertEqual(f["enemy_casts"], [{"name": "Doom", "by": "Boss", "at": [5]}])
        self.assertEqual(wow_deep.active([1, 2, 30], 60), (1 + 1.5 + 1.5) / 60)

    def test_buffs_from_two_and_from_before_the_pull(self):
        f = deep(hit(1, ME, BOSS, "Judgment", 1), aura(5, True, ME, ME, "Wings"), aura(8, True, TWO, ME, "Wings"), aura(10, False, ME, ME, "Wings"), aura(20, False, TWO, ME, "Wings"), aura(6, False, ME, ME, "Food"),
                 aura(50, True, ME, ME, "Late"), aura(4, True, BOSS, ME, "Venom", "DEBUFF"), aura(7, True, ME, BOSS, "Mark", "DEBUFF"), aura(9, False, ME, BOSS, "Mark", "DEBUFF"), end(60))
        me = player(f, ME)
        self.assertEqual({b["name"]: b["spans"] for b in me["buffs"]}, {"Wings": [5, 20], "Food": [0, 6], "Late": [50, 60]})
        self.assertEqual(([b["name"] for b in me["harms"]], me["debuffs"]), (["Venom"], [{"name": "Mark", "up": 2, "spans": [7, 9]}]))

    def test_another_fight_of_the_log_is_not_this_one(self):
        self.assertIsNone(wow_deep.deep([(*wow.parse(x), x) for x in (START, *WHO, end(60))], BEGAN + 999))

    def test_the_lines_around_a_moment(self):
        text = "".join(line(t, "UNIT_DIED", "0", "nil", "0x8", "0x8", "x" * 90, "y", "0x0", "0x0", 0) for t in range(0, 1700))
        begin = wow.parse(text.split("\n")[0])[0]
        with tempfile.TemporaryDirectory() as d:
            plain, packed = Path(d) / "a.txt", Path(d) / "a.txt.zst"
            plain.write_bytes(text.encode() * 1)
            from compression import zstd
            packed.write_bytes(zstd.compress(text.encode()))
            for path in (plain, packed):
                got = [t for t in map(wow_deep.moment, wow_deep.lines_of(path, begin + 1000, begin + 1100)) if t]
                self.assertLessEqual(got[0], begin + 1000)
                self.assertGreaterEqual(got[-1], begin + 1100)
                self.assertEqual(len([t for t in got if begin + 1000 <= t <= begin + 1100]), 101)


if __name__ == "__main__":
    unittest.main()
