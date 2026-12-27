"""agent/disk_win.py: Windows' disk errors out of the System log, and the games' disk that went away."""
import sys
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
import disk_win as dw  # noqa: E402


def event(record, name, id_, *data):
    return (f"<Event xmlns='http://schemas.microsoft.com/win/2004/08/events/event'><System><Provider Name='{name}'/>"
            f"<EventID Qualifiers='49156'>{id_}</EventID><Level>3</Level><EventRecordID>{record}</EventRecordID></System>"
            f"<EventData>{''.join(f'<Data>{d}</Data>' for d in data)}</EventData></Event>")


def log(*events):
    return "<Events>" + "".join(events) + "</Events>"


class Log(unittest.TestCase):
    def test_parse(self):
        xml = log(event(12, "stornvme", 129, r"\Device\RaidPort1"), event(11, "disk", 153, r"\Device\Harddisk1\DR1", "0x2"),
                  event(13, "Microsoft-Windows-Ntfs", 55, "7", "X:"), event(14, "disk", 157, "3"), event(15, "Other", 7))
        self.assertEqual([(d["record"], d["source"], d["id"], d["where"]) for d in dw.parse(xml)],
                         [(11, "disk", 153, r"Harddisk1\DR1"), (12, "stornvme", 129, "RaidPort1"), (13, "ntfs", 55, "X:")])
        self.assertEqual((dw.parse(""), dw.parse("<Events></Events>")), ([], []))

    def test_same_error_once_an_hour(self):
        found, said = dw.parse(log(*(event(i, "stornvme", 129, r"\Device\RaidPort1") for i in range(3)))), {}
        [e] = dw.news(found, said, 10_000)
        self.assertEqual(e["text"], "RaidPort1: the NVMe stopped answering and was reset (3 times).")
        self.assertEqual(dw.news(found, said, 10_000 + 60), [])
        self.assertEqual(len(dw.news(found, said, 10_000 + dw.AGAIN_S)), 1)

    def test_a_volume(self):
        [e] = dw.news(dw.parse(log(event(1, "Ntfs", 55, "X:"))), {}, 10_000)
        self.assertEqual(e["text"], "X: the filesystem is damaged: run chkdsk /f on it.")

    def test_query(self):
        q = dw.query(42)
        self.assertIn("EventRecordID>42", q)
        self.assertEqual(q.count("("), q.count(")"))
        self.assertEqual(q.count("["), q.count("]"))
        self.assertEqual(sum(q.count(f"EventID={i} ") + q.count(f"EventID={i})") for i in {i for _, i in dw.SAYS}), len({i for _, i in dw.SAYS}))


class Games(unittest.TestCase):
    def test_missed_at_the_second_look_once(self):
        st = {}
        self.assertEqual(dw.gone("", st) + dw.gone("", st), [])          # never seen on this machine
        self.assertEqual(dw.gone("X:", st), [])
        self.assertEqual([[e["event"] for e in dw.gone("", st)] for _ in range(3)], [[], ["mount.missing"], []])
        self.assertEqual([e["event"] for e in dw.gone("X:", st)], ["mount.back"])
        self.assertEqual(dw.gone("X:", st), [])


if __name__ == "__main__":
    unittest.main()
