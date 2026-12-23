import json
import sys
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
import wow  # noqa: E402
import wow_plan  # noqa: E402
from wow_plan import Plan  # noqa: E402

FIGHT = {"source": "log", "phases": [
    {"name": "1", "lasts": 100, "hits": [[34, "hit2", "Boom", ""], [70, "hit2", "Boom", ""], [50, "watch", "Orb", ""]]},
    {"name": "2", "anchor": [["Rise", 5]], "after": 60, "every": 80, "hits": [[0, "burst", "Exposed", ""], [40, "hit1", "Pulse", ""]]}]}


def at(plan, kind, text=""):
    return [i["at"] for i in plan.items() if i["kind"] == kind and text in i["text"]]


class Planner(unittest.TestCase):
    def test_defensive_before_the_hit_and_only_when_it_is_back(self):
        p = Plan(FIGHT)
        self.assertEqual(at(p, "def")[:2], [32, 138])
        self.assertEqual(at(p, "heal"), [68])
        self.assertEqual(at(p, "watch", "Orb"), [50])

    def test_a_phase_moves_when_the_log_says_so(self):
        p = Plan(FIGHT)
        self.assertTrue(next(i for i in p.items() if i["at"] == 138)["guessed"])
        self.assertFalse(p.cast(20, "Rise"))                    # too early to be it
        self.assertFalse(p.cast(90, "Other"))
        self.assertTrue(p.cast(125, "Rise"))
        self.assertEqual(p.starts, [(0, 0.0), (1, 120)])
        self.assertEqual(at(p, "def")[0], 158)
        self.assertFalse(p.cast(200, "Rise"))                   # nothing follows the last phase
        self.assertFalse(any(i["guessed"] for i in p.items()))

    def test_wings_wait_for_the_window(self):
        self.assertEqual(at(Plan(FIGHT), "burst")[:4], [3, 63, 123, 183])
        p = Plan(FIGHT)
        p.use(30, "wings")
        self.assertEqual(at(p, "burst")[:2], [100, 180])        # back at 90, the window is at 100; the next at 180
        self.assertIn("potion", next(i for i in p.items() if i["kind"] == "burst")["text"])

    def test_what_was_not_pressed_is_still_there(self):
        p = Plan(FIGHT)
        p.use(3, "wings")
        p.use(50, "potion")                                     # the 34 s hit went by with no defensive
        self.assertEqual(at(p, "def")[0], 68)
        p.use(40, "guard")
        self.assertEqual(at(p, "heal")[0], 68)

    def test_peaks_of_the_last_tries(self):
        p = Plan(None, [{"phase": 0, "at": 48.0, "name": "Smash"}, {"phase": 0, "at": 50.0, "name": "Smash"}])
        self.assertFalse(p.known)
        self.assertEqual(at(p, "def"), [46])                    # one, not two
        self.assertEqual(at(Plan(FIGHT, [{"phase": 0, "at": 36.0, "name": "Boom"}]), "def")[0], 32)

    def test_peaks_found(self):
        usual = [(float(s), "Tick", 10.0) for s in range(100)]
        found = wow_plan.peaks(usual + [(61.0, "Smash", 100.0)], 100, [(0, 0.0), (1, 50.0)])
        self.assertEqual(found, [{"phase": 1, "at": 10.0, "name": "Smash"}])

    def test_phases_of_fixed_length_go_round(self):
        p = Plan({"source": "timers", "phases": [
            {"name": "a", "lasts": 50, "hits": []},
            {"name": "b", "anchor": [["Call", 0]], "after": 10, "lasts": 60, "exact": True, "next": 0, "hits": []}]})
        self.assertTrue(p.cast(40, "Call"))
        self.assertFalse(p.cast(60, "Call"))
        self.assertTrue(p.cast(130, "Call"))                    # the phase in between (100) was never announced
        self.assertEqual([s for i, s in p.starts if i == 1], [40, 130])

    def test_the_file(self):
        for key, f in wow_plan.plans().items():
            if key == "_doc":
                continue
            for i, p in enumerate(f["phases"]):
                self.assertTrue(all(len(h) == 4 and h[1] in ("hit1", "hit2", "burst", "watch") for h in p["hits"]), f["name"])
                n = p.get("next", i + 1)
                self.assertTrue(n >= len(f["phases"]) or "anchor" in f["phases"][n] or p.get("exact"), (f["name"], p["name"]))
            json.dumps(Plan(f).told())

    def test_told_with_the_fight(self):
        r = wow.Reader()
        start = r.feed('12/22/2026 20:30:00.000-3  ENCOUNTER_START,3455,"Vashnik the Malignant",15,20,3004')
        self.assertTrue(start["plan"]["known"])
        e = r.feed('12/22/2026 20:30:04.000-3  SPELL_CAST_SUCCESS,Player-1,"Me",0x511,0x0,0,nil,0x0,0x0,1,"Avenging Wrath",0x2')
        self.assertEqual((e["type"], e["at"]), ("plan", start["at"]))
        self.assertEqual([i["at"] for i in e["plan"]["items"] if i["kind"] == "burst"][0], 64)
        self.assertFalse(r.feed('12/22/2026 20:31:00.000-3  ENCOUNTER_START,3455,"Vashnik",14,20,3004')["plan"]["known"])


if __name__ == "__main__":
    unittest.main()
