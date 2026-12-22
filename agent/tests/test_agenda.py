import json
import sys
import unittest
from datetime import datetime, timedelta
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
import agenda  # noqa: E402

START = datetime(2026, 12, 23, 13, 0)


def ev(title="Dentist", start=START, place=""):
    return {"title": title, "start": start, "place": place}


class Agenda(unittest.TestCase):
    def names(self, events, said, **ago):
        return [(n, d["title"], d["minutes"]) for n, d in agenda.due(events, START - timedelta(**ago), said, 600)]

    def test_each_notice_once_and_on_time(self):
        said = {}
        self.assertEqual(self.names([ev()], said, minutes=10, seconds=1), [])
        self.assertEqual(self.names([ev()], said, minutes=10), [("calendar.soon", "Dentist", 10)])
        self.assertEqual(self.names([ev()], said, minutes=9, seconds=55), [])
        self.assertEqual(self.names([ev()], said, seconds=1), [])
        self.assertEqual(self.names([ev()], said, seconds=0), [("calendar.start", "Dentist", 0)])
        self.assertEqual(self.names([ev()], said, seconds=-5), [])

    def test_two_at_once(self):
        self.assertEqual(len(self.names([ev(), ev("Call")], {}, minutes=10)), 2)

    def test_made_late_moved_or_asleep(self):
        said = {}
        self.assertEqual(self.names([ev()], said, minutes=4), [("calendar.soon", "Dentist", 4)])
        self.assertEqual(self.names([ev(start=START + timedelta(minutes=3))], said, minutes=4), [("calendar.soon", "Dentist", 7)])
        self.assertEqual(self.names([ev()], {}, minutes=-3), [("calendar.start", "Dentist", 3)])
        self.assertEqual(self.names([ev()], {}, minutes=-10), [])

    def test_text(self):
        text = agenda.due([ev(place="Here")], START - timedelta(minutes=10), {}, 600)[0][1]["text"]
        self.assertEqual(text, "Faltam 10 minutos, às 13:00 · Here")
        self.assertTrue(agenda.due([ev()], START - timedelta(seconds=50), {}, 600)[0][1]["text"].startswith("Falta 1 minuto,"))

    def test_old_ones_are_forgotten(self):
        said = {"x": START.timestamp() - 3 * 86400}
        self.names([], said, minutes=0)
        self.assertEqual(said, {})

    def test_parse(self):
        def day(*e):
            return json.dumps(list(e))
        e = {"title": "A", "start-long": "23/12/2026 13:00", "all-day": "False", "location": "Street\n515", "cancelled": ""}
        out = "\n".join([day(e, dict(e, title="B", **{"all-day": "True"}), dict(e, title="C", cancelled="CANCELLED ")), "[]", day(e)])
        self.assertEqual(agenda.parse(out), [{"title": "A", "start": START, "place": "Street 515"}])


if __name__ == "__main__":
    unittest.main()
