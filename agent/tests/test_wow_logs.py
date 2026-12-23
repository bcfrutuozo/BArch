import json
import sys
import tempfile
import unittest
from pathlib import Path
from unittest import mock

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
import wow_logs  # noqa: E402


def player(name, *ids, server="S"):
    gear = [{"id": 0}] * 17
    for slot, i in ids:
        gear[slot] = {"id": i, "name": f"Item {i}", "icon": "INV_X.jpg"}
    return {"name": name, "server": {"name": server}, "gear": gear}


class Logs(unittest.TestCase):
    def test_the_season_s_raid(self):
        e = [{"id": 1, "name": "B"}]
        zones = [{"id": 40, "frozen": False, "encounters": e, "difficulties": [{"id": 5}]}, {"id": 44, "frozen": False, "encounters": e, "difficulties": [{"id": 5}]},
                 {"id": 45, "frozen": False, "encounters": e, "difficulties": [{"id": 10}]}, {"id": 46, "frozen": True, "encounters": e, "difficulties": [{"id": 5}]}]
        self.assertEqual(wow_logs.raid_of(zones)["id"], 44)

    def test_each_player_once(self):
        a, b, c = player("A", (0, 1)), player("B", (0, 1)), player("A", (0, 2), server="T")
        self.assertEqual([p["name"] for p in wow_logs.best_players([[a, b], [a, c]])], ["A", "B", "A"])
        self.assertEqual(len(wow_logs.best_players([[a, b], [a, c]], 1)), 1)

    def test_counts_by_slot(self):
        got = wow_logs.counted([player("A", (10, 5), (11, 6), (14, 9)), player("B", (11, 5))])
        self.assertEqual([(i["id"], i["count"]) for i in got["slots"]["Rings"]], [(5, 2), (6, 1)])
        self.assertEqual((got["slots"]["Back"][0]["icon"][-9:], got["players"]), ("inv_x.jpg", 2))

    def test_question(self):
        q = wow_logs.question([3420], "death-knight", "frost", 5, "dps")
        self.assertIn('e3420: encounter(id: 3420) { characterRankings(className: "DeathKnight", specName: "Frost", difficulty: 5', q)

    def test_heroic_when_mythic_is_empty_and_kept(self):
        zones = {"zones": [{"id": 1, "name": "R", "frozen": False, "encounters": [{"id": 7}], "difficulties": [{"id": 5}]}]}
        answers = [zones, {"e7": {"characterRankings": {"rankings": []}}}, {"e7": {"characterRankings": {"rankings": [player("A", (0, 1))]}}}]
        with tempfile.TemporaryDirectory() as d, mock.patch.multiple(wow_logs, KEY=Path(d) / "k", CACHE=Path(d)), mock.patch.object(wow_logs, "token", return_value="t"), \
                mock.patch.object(wow_logs, "ask", side_effect=answers) as asked:
            self.assertEqual(wow_logs.top("paladin", "holy", "healer"), {})                # no key: nothing is asked
            (Path(d) / "k").write_text(json.dumps({"id": "a", "secret": "b"}))
            first = wow_logs.top("paladin", "holy", "healer", 100000)
            self.assertEqual((first["level"], first["players"], wow_logs.top("paladin", "holy", "healer", 100001)), ("Heroic", 1, first))
            self.assertEqual(asked.call_count, 3)
            self.assertIn("metric: hps", asked.call_args[0][1])


if __name__ == "__main__":
    unittest.main()
