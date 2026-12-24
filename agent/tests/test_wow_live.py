import sys
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
import wow_cores  # noqa: E402
import wow_live  # noqa: E402

ME, TWO, PET, BOSS = "Player-1-ME", "Player-1-TWO", "Pet-0-1", "Creature-0-1"
F = {ME: "0x511", TWO: "0x514", PET: "0x1114", BOSS: "0x10a48", "Player-9-FAR": "0x518"}


def line(at, *f):
    return f"12/24/2026 20:{30 + int(at) // 60:02d}:{at % 60:06.3f}-3  " + ",".join(str(x) for x in f) + "\r\n"


def units(src, dst):
    return src, "Boss" if src == BOSS else src.split("-")[-1] + "-Realm-US", F[src], "0x0", dst, dst.split("-")[-1] + "-Realm-US" if dst != BOSS else "Boss", F[dst], "0x0"


def info(of, owner="0", now=50, most=100):
    return of, owner, now, most, *["0"] * 15


def hit(at, src, dst, spell, amount, crit="nil", absorbed=0, now=50):
    return line(at, "SPELL_DAMAGE", *units(src, dst), 1, spell, "0x2", *info(dst, now=now), amount, amount, -1, 1, 0, 0, absorbed, crit, "nil", "nil", "ST")


def swing(at, src, dst, amount, owner="0", kind="SWING_DAMAGE"):
    return line(at, kind, *units(src, dst), *info(src, owner), amount, amount, -1, 1, 0, 0, 0, "nil", "nil", "nil")


def heal(at, src, dst, spell, amount, over):
    return line(at, "SPELL_HEAL", *units(src, dst), 1, spell, "0x2", *info(dst), amount, amount, over, 0, "nil")


def died(at, who, feigned=0):
    return line(at, "UNIT_DIED", "0", "nil", "0x8", "0x8", who, who.split("-")[-1], F[who], "0x0", feigned)


START = line(0, "ENCOUNTER_START", 1, "Boss", 14, 20, 3004)
WHO = [line(0, "COMBATANT_INFO", g, 0, 1, s, "[(1", 2, "1)]") for g, s in ((ME, 70), (TWO, 253))]


def end(at, kill=1):
    return line(at, "ENCOUNTER_END", 1, "Boss", 14, 20, kill, 1)


def fights(*lines):
    m = wow_live.Meter()
    return [f for f in map(m.feed, lines) if f], m


def player(f, guid):
    return next(p for p in f["players"] if p["id"] == guid)


class Live(unittest.TestCase):
    def test_damage_by_spell_and_over_time(self):
        (f,), _ = fights(START, *WHO, hit(1, ME, BOSS, "Judgment", 100, "1"), hit(1.5, ME, BOSS, "Judgment", 300), swing(30, ME, BOSS, 50), end(60))
        me = player(f, ME)
        self.assertEqual((f["name"], f["difficulty"], f["kill"], f["seconds"], f["live"]), ("Boss", "Normal", True, 60, False))
        self.assertTrue(me["me"])
        self.assertEqual((me["class"], me["damage"]["total"]), ("paladin", 450))
        top = me["damage"]["spells"][0]
        self.assertEqual((top["name"], top["total"], top["hits"], top["crits"], top["most"]), ("Judgment", 400, 2, 1, 300))
        self.assertEqual((f["step"], me["damage"]["line"][0], me["damage"]["line"][15]), (2, 200, 25))
        self.assertEqual(me["damage"]["others"], [["Boss", 450]])

    def test_a_pet_is_its_owners_even_before_the_log_tells(self):
        (f,), _ = fights(START, *WHO, hit(1, PET, BOSS, "Bite", 100), swing(2, PET, BOSS, 40, TWO), hit(3, PET, BOSS, "Bite", 10), end(60))
        two = player(f, TWO)
        self.assertEqual(two["damage"]["total"], 150)
        self.assertEqual({(s["name"], s["pet"], s["total"]) for s in two["damage"]["spells"]}, {("Bite", "1", 110), ("Melee", "1", 40)})
        self.assertEqual([p["id"] for p in f["players"]].count(PET), 0)

    def test_healing_without_what_was_too_much_and_shields(self):
        shield = line(4, "SPELL_ABSORBED", *units(BOSS, TWO), *units(ME, ME)[:4], 5, "Bubble", "0x2", 70, 900, "nil")
        stagger = line(5, "SPELL_ABSORBED", *units(BOSS, TWO), *units(TWO, TWO)[:4], wow_live.STAGGER, "Stagger", "0x1", 999, 999, "nil")
        (f,), _ = fights(START, *WHO, heal(1, ME, TWO, "Flash", 100, 40), shield, stagger, end(60))
        self.assertEqual((player(f, ME)["healing"]["total"], player(f, ME)["healing"]["over"]), (130, 40))
        self.assertEqual(player(f, TWO)["healing"]["total"], 0)

    def test_a_death_tells_its_last_seconds(self):
        (f,), _ = fights(START, *WHO, hit(1, BOSS, ME, "Old", 5), heal(18, TWO, ME, "Mend", 30, 0), hit(20, BOSS, ME, "Doom", 900, absorbed=100, now=0), died(20, ME), heal(21, ME, ME, "Late", 1, 0),
                         died(30, TWO, 1), end(60, 0))
        (d,) = f["deaths"]
        self.assertEqual((d["name"], d["me"], d["at"], d["to"], d["by"]), ("ME", True, 20, "Doom", "Boss"))
        self.assertEqual([(m["name"], m["amount"], m["health"]) for m in d["recap"]], [("Mend", 30, 50), ("Doom", -900, 0)])
        self.assertEqual((player(f, ME)["taken"]["total"], player(f, ME)["dead"], f["kill"]), (1005, True, False))

    def test_a_melee_hit_counts_once(self):
        (f,), _ = fights(START, *WHO, swing(1, BOSS, ME, 80), swing(1, BOSS, ME, 80, kind="SWING_DAMAGE_LANDED"), died(2, ME), end(60))
        self.assertEqual((player(f, ME)["taken"]["total"], len(f["deaths"][0]["recap"])), (80, 1))

    def test_a_pull_with_no_boss_ends_when_nobody_hits(self):
        told, m = fights(hit(0, ME, BOSS, "Judgment", 10), hit(20, ME, BOSS, "Judgment", 10), hit(24, ME, BOSS, "Judgment", 10), heal(40, ME, TWO, "Flash", 9, 0))
        self.assertEqual([], told[1:])
        told, m = fights(*[hit(t, ME, BOSS, "Judgment", 10) for t in range(0, 21, 5)], heal(40, ME, TWO, "Flash", 9, 0))
        self.assertEqual((told[0]["kind"], told[0]["name"], told[0]["seconds"]), ("other", "Boss", 20))
        self.assertIsNone(m.fight)

    def test_a_fight_the_game_writes_in_parts_is_one(self):
        m = wow_live.Meter()
        for t in (0, 7, 14, 20):
            m.feed(hit(t, ME, BOSS, "Judgment", 10))
        first = m.so_far()
        self.assertEqual((first["live"], first["seconds"], first["players"][0]["damage"]["total"]), (False, 20, 40))
        self.assertTrue(m.fight.live)
        for t in (25, 30):
            m.feed(hit(t, ME, BOSS, "Judgment", 10))
        last = m.finish()
        self.assertEqual((last["id"], last["seconds"], last["players"][0]["damage"]["total"]), (first["id"], 30, 60))

    def test_who_is_not_with_me_is_left_out(self):
        told, m = fights(hit(0, "Player-9-FAR", BOSS, "Judgment", 10))
        self.assertIsNone(m.fight)

    def test_interrupts_dispels_and_casts(self):
        def did(kind, what):
            return line(5, kind, *units(ME, BOSS), 1, "Rebuke", "0x1", 2, what, 32)
        cast = line(1, "SPELL_CAST_SUCCESS", *units(ME, BOSS), 1, "Judgment", "0x2", *info(ME))
        (f,), _ = fights(START, *WHO, cast, hit(1, ME, BOSS, "Judgment", 10), did("SPELL_INTERRUPT", "Nova"), did("SPELL_DISPEL", "Venom"), end(60))
        me = player(f, ME)
        self.assertEqual((me["interrupts"], me["dispels"], me["damage"]["spells"][0]["casts"]), ([("Nova", 1)], [("Venom", 1)], 1))

    def test_what_is_kept(self):
        many = [{"id": i, "kind": "other"} for i in range(20)] + [{"id": 100, "kind": "boss"}]
        self.assertEqual(wow_live.too_many(many), set(range(8)))
        self.assertEqual([wow_live.following(["a", "b", "c"], x) for x in (None, "a", "c", "gone")], ["c", "b", None, "c"])
        self.assertEqual([wow_live.step_of(s) for s in (60, 240, 241, 2000)], [2, 2, 4, 32])

    def test_the_cores_without_the_big_cache(self):
        self.assertEqual(wow_cores.spare([(96, {0, 1}), (32, {2, 3})]), {2, 3})
        self.assertEqual(wow_cores.spare([(32, {0, 1}), (32, {2, 3})]), set())
        self.assertEqual(wow_cores.spare([]), set())

        def record(size, mask, level=3):
            body = bytes([level, 16, 64, 0]) + size.to_bytes(4, "little") + bytes(4) + bytes(18) + (1).to_bytes(2, "little") + mask.to_bytes(8, "little") + bytes(8)
            return (2).to_bytes(4, "little") + (len(body) + 8).to_bytes(4, "little") + body
        self.assertEqual(wow_cores.read_windows(record(96, 3) + record(1, 1, 2) + record(32, 12)), [(96, {0, 1}), (32, {2, 3})])


if __name__ == "__main__":
    unittest.main()
