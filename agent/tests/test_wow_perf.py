"""agent/wow_perf.py over what BArch Export's Perf.lua leaves, run outside the game when there is a Lua."""
import shutil
import subprocess
import sys
import unittest
from pathlib import Path

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE.parent))
import wow_perf  # noqa: E402

STUB = r'''
local handler, clock, ms = nil, 100, 0
function CreateFrame() return { RegisterEvent = function() end, SetScript = function(_, _, fn) handler = fn end } end
function GetTime() return clock end
function GetFramerate() return 120.7 end
time = os.time
Enum = { AddOnProfilerMetric = { EncounterAverageTime = 1, PeakTime = 2, CountTimeOver5Ms = 3, CountTimeOver10Ms = 4, CountTimeOver50Ms = 5 } }
C_AddOns = { GetNumAddOns = function() return 3 end, IsAddOnLoaded = function(i) return i < 3 end, GetAddOnInfo = function(i) return ({ "Details", "Idle", "Off" })[i] end }
C_AddOnProfiler = { IsEnabled = function() return true end, GetAddOnMetric = function(name, m) return name == "Details" and (m == 1 and 0.5 or m == 2 and 30 or 10 + ms) or 0 end }
dofile(arg[1])
handler(nil, "ENCOUNTER_END", 1, "No start", 16, 20, 1)
handler(nil, "ENCOUNTER_START", 1, "Boss", 15, 20)
clock, ms = 160, 7
handler(nil, "ENCOUNTER_END", 1, "Boss", 15, 20, 1)
local f = BArchPerfDB[1]
print(string.format('BArchPerfDB = {\n{\n["at"] = %d,\n["boss"] = "%s",\n["kill"] = %s,\n["seconds"] = %d,\n["fps"] = %d,\n["addons"] = "%s",\n}, -- [1]\n}', f.at, f.boss, tostring(f.kill), f.seconds, f.fps, f.addons))
print("Fights = " .. #BArchPerfDB)
'''


class Perf(unittest.TestCase):
    @unittest.skipUnless(shutil.which("luajit") or shutil.which("lua"), "no Lua")
    def test_the_addon_run_outside_the_game(self):
        lua = shutil.which("luajit") or shutil.which("lua")
        addon = HERE.parent / "wow_addon/BArchExport/Perf.lua"
        text = subprocess.run([lua, "-", str(addon)], input=STUB, capture_output=True, text=True, check=True).stdout
        self.assertIn("Fights = 1", text)                                  # an end without its start is not a fight
        fight = wow_perf.parse(text)[0]
        self.assertEqual((fight["boss"], fight["seconds"], fight["kill"], fight["fps"]), ("Boss", 60, True, 120))
        self.assertEqual(fight["addons"], {"Details": (0.5, 30.0, 7, 7, 7)})   # only what cost something, the counts of this fight

    def test_total_weighs_by_length(self):
        fights = [{"seconds": 100, "addons": {"A": (1.0, 5.0, 1, 0, 0), "B": (0.1, 9.0, 0, 0, 0)}}, {"seconds": 300, "addons": {"A": (2.0, 4.0, 2, 1, 0)}}]
        got = wow_perf.total(fights)
        self.assertEqual([r[0] for r in got], ["A", "B"])
        self.assertEqual(got[0][1:], (1.75, 5.0, 3, 1, 0))

    def test_no_fights(self):
        self.assertEqual(wow_perf.parse("BArchExportDB = {\n}\n"), [])
