import json
import sys
import tempfile
import unittest
from datetime import datetime, timezone
from pathlib import Path
from unittest import mock

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
import wow_week as w  # noqa: E402


def week(**over):
    return {"slots": {}, "enchants": {}, "gems": {}, "embellishments": [], "stats": {}, "order": [], "hero": {}, "talents": {}} | over


def rows(*pairs):
    return [{"name": n, "id": 1, "count": c} for n, c in pairs]


class Reset(unittest.TestCase):
    def test_tuesday(self):
        at = lambda *x: datetime(2026, 12, *x, tzinfo=timezone.utc).timestamp()                                     # noqa: E731
        for now, day in (((22, 14, 59), 15), ((22, 15, 0), 22), ((28, 23, 0), 22), ((29, 15, 1), 29)):
            self.assertEqual(w.last_reset(at(*now)).day, day)
        self.assertEqual(w.last_reset(at(22, 16), "eu").day, 16)


class Compared(unittest.TestCase):
    def titles(self, was, now, mode="mm"):
        return [c["title"] for c in w.compared(week(**was), week(**now), mode)]

    def test_nothing(self):
        same = {"slots": {"Head": rows(("A", 30))}, "stats": {"Haste": 900, "Mastery": 800}, "order": ["Haste"], "hero": {"X": 40}, "talents": {"T": 30}}
        self.assertEqual(self.titles(same, same), [])

    def test_a_new_first_needs_players_behind_it(self):
        self.assertEqual(self.titles({"slots": {"Head": rows(("A", 26), ("B", 24))}}, {"slots": {"Head": rows(("B", 26), ("A", 24))}}), [])
        self.assertEqual(self.titles({"slots": {"Head": rows(("A", 40), ("B", 10))}}, {"slots": {"Head": rows(("B", 30), ("A", 20))}}), ["Head: B (30 of 50)"])

    def test_pairs(self):
        was = {"slots": {"Trinkets": rows(("A", 45), ("B", 40), ("C", 5))}}
        self.assertEqual(self.titles(was, {"slots": {"Trinkets": rows(("B", 45), ("A", 44), ("C", 5))}}), [])          # the same two
        self.assertEqual(self.titles(was, {"slots": {"Trinkets": rows(("A", 45), ("C", 38), ("B", 9))}}), ["Trinkets: C (38 of 50)"])

    def test_order_of_the_news(self):
        was = {"hero": {"X": 45, "Y": 5}, "order": ["Haste", "Mastery"], "talents": {"T": 40, "U": 5}, "stats": {"Haste": 600, "Mastery": 400}, "gems": {"Prismatic": rows(("G", 50))}}
        now = {"hero": {"X": 10, "Y": 40}, "order": ["Mastery", "Haste"], "talents": {"T": 10, "U": 40}, "stats": {"Haste": 400, "Mastery": 600}, "gems": {"Prismatic": rows(("H", 50))}}
        self.assertEqual(self.titles(was, now), ["Hero talents: Y instead of X", "Talents moved", "Stat order: Mastery > Haste", "Less Haste", "More Mastery", "Gems: H (50 of 50)"])

    def test_raid_has_no_counts(self):
        was = {"slots": {"Head": [{"name": "A", "id": 1}]}, "builds": {"Raid": "CYEA" + "A" * 30 + "b"}, "carry": {"Flask": ["F"]}}
        now = {"slots": {"Head": [{"name": "B", "id": 2}]}, "builds": {"Raid": "CYEA" + "A" * 30 + "c", "New Raid": "C"}, "carry": {"Flask": ["G"]}}
        self.assertEqual(self.titles(was, now, "raid"), ["Build changed: Raid", "New build: New Raid", "Head: B", "Flask: G"])

    def test_a_part_that_could_not_be_read_is_no_news(self):
        full = {"slots": {"Head": rows(("A", 40))}, "hero": {"X": 40}, "talents": {"T": 40}, "order": ["Haste"], "stats": {"Haste": 900}}
        self.assertEqual(self.titles(full, {}), [])
        self.assertEqual(self.titles({}, full), [])


class Mine(unittest.TestCase):
    def test_simulations(self):
        fight = {"id": "boss", "name": "Boss", "gain": 0.1, "error": 0.1, "changes": [], "talents": {"code": "A" * 40, "name": "Now", "change": False}}
        new = {**fight, "gain": 8.1, "talents": {"code": "A" * 40 + "b", "name": "Templar", "change": True}}
        self.assertEqual([x["why"] for x in w.simulated({"fights": [fight]}, {"fights": [new]})], ["talents Templar."])
        self.assertEqual(w.simulated({"fights": [new]}, {"fights": [new]}), [])
        self.assertEqual(w.simulated(None, {"fights": [new]}), [])

    def test_places(self):
        got = w.moves({"meta": {"dps/mm": ["Arms Warrior", "Beast Mastery Hunter"]}}, {"meta": {"dps/mm": ["Beast Mastery Hunter", "Arms Warrior"]}}, "mm")
        self.assertEqual([(x["id"], x["place"], x["up"]) for x in got["dps"]], [("hunter/beast-mastery", 1, 1), ("warrior/arms", 2, -1)])

    def test_update_is_done_once_a_week(self):
        with tempfile.TemporaryDirectory() as d, mock.patch.object(w, "WEEKS", Path(d)), mock.patch.object(w, "reachable", lambda: True), \
                mock.patch.object(w, "newer_simulator", lambda: None), mock.patch.object(w, "again", lambda *_: {}), mock.patch.object(w, "mine", lambda: [("r/me", "paladin/holy", "pve")]), \
                mock.patch.object(w.armory, "region", lambda: "us"):
            reads = []

            def read(reset, _):
                reads.append(1)
                return {"week": f"{reset:%Y-%m-%d}", "at": 1, "specs": {"paladin/holy/mm": week(slots={"Head": rows(("New", 40))})}, "meta": {}, "missing": []}
            with mock.patch.object(w, "read_week", read):
                w.save(Path(d, "2020-01-07.json.gz"), {"week": "2020-01-07", "at": 1, "specs": {"paladin/holy/mm": week(slots={"Head": rows(("Old", 40))})}, "meta": {}, "missing": []})
                first, second = w.update(False, lambda *_: None), w.update(False, lambda *_: None)
            self.assertEqual((first["news"], second["new"], len(reads)), (["Me, Holy: Mythic+: Head: New (40 of 50)"], False, 1))
            self.assertEqual(len(json.loads(json.dumps(w.show("paladin/holy", "mm")))["changes"]), 1)
            with w.held(Path(d, "updating")):
                self.assertEqual(w.update(True, lambda *_: None), {})
            with mock.patch.object(w, "read_week", read):               # the file stays, the lock does not
                self.assertTrue(w.update(True, lambda *_: None)["new"])


if __name__ == "__main__":
    unittest.main()
