import sys
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
import wow  # noqa: E402
import wow_progress  # noqa: E402

ME, PAL, WAR, MAGE = "Player-1-ME", "Player-1-PAL", "Player-2-WAR", "Player-2-MAGE"
F = {ME: "0x511", PAL: "0x512", WAR: "0x548", MAGE: "0x548"}
SPEC = {ME: 70, PAL: 65, WAR: 71, MAGE: 64}


def line(at, *f):
    return f"12/22/2026 20:{30 + int(at) // 60:02d}:{at % 60:06.3f}-3  " + ",".join(str(x) for x in f) + "\r\n"


def unit(kind, at, src, dst, spell, *more):
    return line(at, kind, src, src[9:] + "-Realm-US", F[src], "0x0", dst, dst[9:] + "-Realm-US", F[dst], "0x0", 1, spell, "0x1", *more)


def hit(at, src, dst, spell, amount):
    return unit("SPELL_DAMAGE", at, src, dst, spell, *["0"] * 19, amount, amount)


def cast(at, who, spell):
    return unit("SPELL_CAST_SUCCESS", at, who, who, spell, who)


def dead(at, who):
    return line(at, "UNIT_DIED", "0", "nil", "0x8", "0x8", who, who[9:] + "-Realm-US", F[who], "0x0", 0)


def start(at, bracket, teams=None):
    teams = teams or {ME: 0, PAL: 0, WAR: 1, MAGE: 1}
    return [line(at, "ARENA_MATCH_START", 1505, 33, bracket, 0)] + [line(at, "COMBATANT_INFO", g, t, 10, 20, SPEC[g], "[(1", 2, "1)]") for g, t in teams.items()]


def read(lines, reader=None):
    reader = reader or wow.Reader()
    return [e for e in map(reader.feed, [cast(0, ME, "Judgment"), *lines]) if e]


class Match(unittest.TestCase):
    def match(self, *body, won=1, bracket="2v2"):
        return read([*start(1, bracket), *body, line(101, "ARENA_MATCH_END", won, 100, 1500, 1600)])[-1]["fight"]

    def test_a_loss(self):
        f = self.match(cast(2, ME, "Divine Protection"), hit(10, ME, WAR, "Judgment", 500), hit(30, ME, PAL, "Nothing", 900),
                       unit("SPELL_AURA_APPLIED", 88, WAR, ME, "Storm Bolt", "DEBUFF"), hit(89, WAR, ME, "Execute", 700), hit(89.5, MAGE, ME, "Ice Lance", 100),
                       dead(90, ME), unit("SPELL_AURA_REMOVED", 90, WAR, ME, "Storm Bolt", "DEBUFF"))
        self.assertEqual((f["won"], f["bracket"], f["rating"], f["vs"], f["with"], f["dps"]), (False, "2v2", 1500, ["Arms Warrior", "Frost Mage"], ["Holy Paladin"], 5))
        d = f["my_death"]
        self.assertEqual(f["saves"], [{"name": "Divine Protection", "at": [1.0]}])       # ready is not used
        self.assertEqual((d["by"], d["held"], d["hits"][0]["name"], d["ready"]), ("Arms Warrior", "Storm Bolt", "Execute", ["Divine Shield", "Divine Protection"]))
        self.assertEqual(f["tips"][:2], ["You died at 1:29 to Execute and Ice Lance (Arms Warrior), with Divine Shield and Divine Protection ready.",
                                         "You died in Storm Bolt with the trinket unused."])

    def test_a_defensive_on_cooldown_is_not_ready(self):
        d = self.match(cast(20, ME, "Divine Shield"), cast(60, ME, "Divine Protection"), hit(89, WAR, ME, "Execute", 7), dead(90, ME))["my_death"]
        self.assertEqual(d["ready"], [])

    def test_control_counts_once(self):
        f = self.match(unit("SPELL_AURA_APPLIED", 11, WAR, ME, "Storm Bolt", "DEBUFF"), unit("SPELL_AURA_APPLIED", 13, MAGE, ME, "Polymorph", "DEBUFF"),
                       unit("SPELL_AURA_REMOVED", 15, WAR, ME, "Storm Bolt", "DEBUFF"), unit("SPELL_AURA_REMOVED", 19, MAGE, ME, "Polymorph", "DEBUFF"),
                       unit("SPELL_AURA_APPLIED", 30, PAL, ME, "Silence", "DEBUFF"), won=0)
        self.assertEqual((f["won"], f["control"]["seconds"], f["control"]["times"], f["control"]["longest"][0]["by"]), (True, 8.0, 2, "Frost Mage"))
        self.assertIn("trinket was never used", f["tips"][0])

    def test_solo_shuffle_rounds(self):
        reader = wow.Reader()
        told = read([*start(1, "Rated Solo Shuffle"), dead(40, WAR), *start(60, "Rated Solo Shuffle", {ME: 1, WAR: 1, PAL: 0, MAGE: 0}), dead(90, WAR),
                     line(100, "ARENA_MATCH_END", 0, 100, 0, 0)], reader)
        rounds = [e["fight"] for e in told if e["type"] == "end"]
        self.assertEqual([(f["round"], f["won"], f["bracket"], f["vs"]) for f in rounds],
                         [(1, True, "solo", ["Arms Warrior", "Frost Mage"]), (2, False, "solo", ["Frost Mage", "Holy Paladin"])])
        a = wow_progress.arenas(reader.arenas)["solo"]
        self.assertEqual((a["won"], a["lost"], a["matches"], len(a["versus"])), (1, 1, 2, 2))

    def test_leaving_and_bosses_after(self):
        told = read([*start(1, "3v3"), line(50, "ZONE_CHANGE", 0, "City", 0), line(60, "ENCOUNTER_START", 1, "Boss", 15, 20, 1)])
        self.assertEqual([e["type"] for e in told], ["arena", "reset", "start"])


if __name__ == "__main__":
    unittest.main()
