import json
import os
import sys
import tempfile
import unittest
from pathlib import Path
from unittest import mock

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
import perf  # noqa: E402

BIN10, BIN50 = 301, 462                          # 10.0 and 49.8 ms


def head(**more):
    return {"v": 1, "began": 1_800_000_000, "exe": "wow.exe", "system": "windows", "kernel": "26300.1", "os": "Windows 11", "driver": "600.1", "gpu": "RTX", "width": 3840, "height": 2160} | more


def minute(start=0, n=60, slow=0, front=1, fps=100, ram=7000, gpu=80):
    frames = n * fps if front else 0
    return {"at": list(range(start, start + n)), "frames": frames, "ms": frames * 10.0, "bins": {str(BIN10): frames - slow, str(BIN50): slow} if frames else {}, "hitched": slow,
            "hitches": [[start, 50]] * slow, "fps": [fps] * n, "worst": [12.0] * n, "cpu": [2.0] * n, "all": [20] * n, "ram": [ram] * n, "gpu": [gpu] * n, "front": [front] * n}


class Perf(unittest.TestCase):
    def test_names(self):
        self.assertEqual(perf.game_name("Wow.exe"), "World of Warcraft")
        self.assertEqual(perf.game_name("game.exe", r"G:\SteamLibrary\steamapps\common\Some Game\bin\game.exe"), "Some Game")
        self.assertEqual(perf.game_name("tool.exe", "C:/x/tool.exe"), "tool")

    def test_low(self):
        self.assertAlmostEqual(perf.low({BIN10: 990, BIN50: 10}, .01), 20, delta=.3)
        self.assertAlmostEqual(perf.low({BIN10: 1000}, .01), 100, delta=1)
        self.assertIsNone(perf.low({}, .01))

    def test_summary_counts_only_the_front(self):
        s = perf.summary(head(), [minute(slow=60), minute(60, front=0, ram=100, gpu=99), minute(120, gpu=97)])
        self.assertEqual((s["seconds"], s["frames"], s["hitches"], s["game"]), (120, 12000, 60, "World of Warcraft"))
        self.assertAlmostEqual(s["fps"], 100)
        self.assertEqual((s["ram"], s["gpu_full"], s["card"]), (7000, 50, "RTX"))
        self.assertIsNone(s["watts"])

    def test_a_cut_line_is_dropped(self):
        h, m, ended = perf.parse(json.dumps(head()) + "\n" + json.dumps(minute()) + "\n" + json.dumps(minute())[:50])
        self.assertEqual((h["exe"], len(m), ended), ("wow.exe", 1, False))

    def test_compare(self):
        a = perf.summary(head(), [minute()])
        b = perf.summary(head(system="linux", kernel="7.1.2-cachyos", began=1_800_100_000, driver="601"), [minute(fps=50)])
        c = perf.summary(head(system="linux", kernel="7.2.0-cachyos", began=1_800_200_000, driver="601"), [minute(), minute(60, slow=100)])
        rows = perf.compare([a, b, c])
        self.assertEqual([r["name"] for r in rows], ["Linux 7.2.0-cachyos", "Linux 7.1.2-cachyos", "Windows 26300.1"])
        self.assertAlmostEqual(rows[0]["hitches_hour"], 3000)
        both = perf.compare([a, b, c], "system")
        self.assertEqual([(r["name"], r["sessions"], r["seconds"]) for r in both], [("Linux", 2, 180), ("Windows", 1, 60)])
        self.assertEqual(perf.differences([a, b, c]), ["NVIDIA driver: 601 on Linux, 600.1 on Windows"])
        self.assertEqual(perf.differences([b, c]), [])

    def test_along(self):
        lines = perf.along([minute(i * 60) for i in range(20)] + [minute(1200, front=0)], 1000, 100)
        self.assertEqual(len(lines["ram"]), 97)
        self.assertEqual(len(lines["fps"]), 93)                  # not the minute behind
        self.assertEqual(lines["fps"][0], {"t": 1006.5, "v": 100})

    def test_thin_keeps_the_sums(self):
        full = [minute(slow=60), minute(60, front=0), minute(120)]
        full[2]["front"][:30] = [0] * 30
        small = perf.thin(full)
        a, b = perf.summary(head(), full), perf.summary(head(), small)
        self.assertEqual(a, b)
        self.assertEqual(perf.thin(small), small)
        self.assertLess(len(json.dumps(small)), len(json.dumps(full)) / 4)

    def test_files(self):
        with tempfile.TemporaryDirectory() as d, mock.patch.dict(os.environ, {"BARCH_PERF_DIR": d + "/p", "XDG_STATE_HOME": d + "/s", "BARCH_PERF_CONF": d + "/c.json"}):
            os.mkdir(d + "/p")
            i = "20270115-080000-windows-wow"
            file = Path(d, "p", i + ".jsonl")
            file.write_text("\n".join(json.dumps(x) for x in (head(), minute(), {"end": 1})) + "\n")
            Path(d, "p", "other.jsonl").write_text("{}")
            now = 1_800_001_000
            self.assertEqual([s["id"] for s in perf.sessions(now)], [i])
            with mock.patch.object(perf, "parse", side_effect=AssertionError):          # from the index
                self.assertEqual(perf.sessions(now)[0]["seconds"], 60)
            before = file.stat().st_size
            self.assertEqual(perf.sessions(now + 100 * 86400)[0]["seconds"], 60)
            self.assertLess(file.stat().st_size, before / 2)
            self.assertEqual(perf.show(i)["summary"]["frames"], 6000)
            self.assertIn("World of Warcraft", perf.text())
            perf.configure(lambda c: c.update(record=False))
            self.assertFalse(perf.listing()["record"])
            for bad in ("../x", "x", i + "/.."):
                with self.assertRaises(SystemExit):
                    perf.file_of(bad)
            perf.main(["delete", i])
            self.assertEqual(perf.sessions(now), [])


if __name__ == "__main__":
    unittest.main()
