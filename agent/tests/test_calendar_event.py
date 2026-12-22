import os
import sys
import time
import unittest

sys.path.insert(0, os.path.join(os.path.dirname(__file__), ".."))
import calendar_event as c  # noqa: E402

ICS = "\r\n".join([
    "BEGIN:VCALENDAR", "VERSION:2.0", "BEGIN:VTIMEZONE", "TZID:America/Sao_Paulo", "BEGIN:STANDARD",
    "DTSTART:20160221T000000", "END:STANDARD", "END:VTIMEZONE", "BEGIN:VEVENT", "UID:u", "SUMMARY:Old\\, name",
    'X-APPLE-STRUCTURED-LOCATION;X-TITLE="A: b":geo:-1\\,', " 2", "LOCATION:There",
    "DTSTART;TZID=America/Sao_Paulo:20261223T130000", "DTEND;TZID=America/Sao_Paulo:20261223T140000", "SEQUENCE:1",
    "X-AXIGEN-CONFERENCE:", "BEGIN:VALARM", "SUMMARY:alarm", "END:VALARM", "END:VEVENT", "END:VCALENDAR", ""])


@unittest.skipUnless(hasattr(time, "tzset"), "needs tzset")
class Event(unittest.TestCase):
    def setUp(self):
        self.tz = os.environ.get("TZ")
        os.environ["TZ"] = "America/Sao_Paulo"
        time.tzset()

    def tearDown(self):
        os.environ.pop("TZ")
        if self.tz is not None:
            os.environ["TZ"] = self.tz
        time.tzset()

    def after(self, ics=ICS, **change):
        out = c.apply(ics, change)
        return out, c.describe(out)

    def test_describe(self):
        d = c.describe(ICS)
        self.assertEqual((d["title"], d["place"], d["date"], d["start"], d["end"]),
                         ("Old, name", "There", "23/12/2026", "13:00", "14:00"))
        self.assertFalse(d["allDay"] or d["repeats"] or d["guests"])

    def test_title_leaves_the_rest(self):
        out, d = self.after(title="Néw; one, " + "ç" * 80)
        self.assertEqual(d["title"], "Néw; one, " + "ç" * 80)
        self.assertTrue(all(len(line.encode()) <= 75 for line in out.split("\r\n")))
        for kept in ("SUMMARY:alarm", "X-APPLE-STRUCTURED-LOCATION", "X-AXIGEN-CONFERENCE:", "SEQUENCE:2",
                     "DTSTART:20160221T000000", "DTSTART;TZID=America/Sao_Paulo:20261223T130000"):
            self.assertIn(kept, out)

    def test_place_drops_the_old_map(self):
        out, d = self.after(place="Here")
        self.assertEqual(d["place"], "Here")
        self.assertNotIn("X-APPLE-STRUCTURED", out)

    def test_times(self):
        self.assertEqual([self.after(start="15")[1][k] for k in ("start", "end")], ["15:00", "16:00"])
        self.assertEqual(self.after(end="16:30")[1]["end"], "16:30")
        out, d = self.after(date="24/12/2026", start="23:00", end="0:30")
        self.assertIn("DTEND;TZID=America/Sao_Paulo:20261225T003000", out)
        self.assertEqual(d["date"], "24/12/2026")

    def test_other_zones(self):
        utc = ICS.replace("DTSTART;TZID=America/Sao_Paulo:20261223T130000", "DTSTART:20261223T160000Z")
        self.assertEqual(c.describe(utc)["start"], "13:00")
        self.assertIn("DTSTART:20261223T180000Z", self.after(utc, start="15:00")[0])
        ny = ICS.replace("DTSTART;TZID=America/Sao_Paulo:20261223T130000", "DTSTART;TZID=America/New_York:20261223T110000")
        self.assertIn("DTSTART;TZID=America/New_York:20261223T130000", self.after(ny, start="15:00")[0])

    def test_duration_becomes_an_end(self):
        out, d = self.after(ICS.replace("DTEND;TZID=America/Sao_Paulo:20261223T140000", "DURATION:PT1H30M"), start="15:00")
        self.assertEqual(d["end"], "16:30")
        self.assertNotIn("DURATION", out)

    def test_all_day(self):
        ics = ICS.replace("DTSTART;TZID=America/Sao_Paulo:20261223T130000", "DTSTART;VALUE=DATE:20261223") \
                 .replace("DTEND;TZID=America/Sao_Paulo:20261223T140000", "DTEND;VALUE=DATE:20261225")
        self.assertIn("DTEND;VALUE=DATE:20261228", self.after(ics, date="26/12/2026")[0])
        with self.assertRaises(c.Refused):
            c.apply(ics, {"start": "10:00"})

    def test_create(self):
        out = c.create("id", {"title": "A; b", "date": "24/12/2026", "start": "23:30", "place": "Here"})
        self.assertIn("DTSTART:20261225T023000Z", out)
        d = c.describe(out)
        self.assertEqual((d["title"], d["place"], d["date"], d["start"], d["end"]),
                         ("A; b", "Here", "24/12/2026", "23:30", "00:30"))
        self.assertEqual(c.describe(c.create("id", {"title": "x", "date": "1/1/2027", "start": "9", "end": "11"}))["end"], "11:00")
        whole = c.create("id", {"title": "x", "date": "31/12/2026"})
        self.assertIn("DTEND;VALUE=DATE:20270101", whole)
        self.assertTrue(c.describe(whole)["allDay"])
        for bad in ({"title": "", "date": "1/1/2027"}, {"title": "x", "date": ""}, {"title": "x", "date": "1/1/2027", "start": "x"}):
            with self.assertRaises(c.Refused):
                c.create("id", bad)

    def test_refusals(self):
        guests = ICS.replace("SEQUENCE:1", "SEQUENCE:1\r\nATTENDEE:mailto:a@example.com")
        repeats = ICS.replace("SEQUENCE:1", "SEQUENCE:1\r\nRRULE:FREQ=YEARLY")
        self.assertEqual(self.after(repeats, title="x")[1]["title"], "x")
        for ics, change in ((guests, {"title": "x"}), (repeats, {"date": "1/1/2027"}), (ICS, {"title": " "}),
                            (ICS, {"date": "2026-12-23"}), (ICS, {"start": "25:00"})):
            with self.assertRaises(c.Refused):
                c.apply(ics, change)


if __name__ == "__main__":
    unittest.main()
