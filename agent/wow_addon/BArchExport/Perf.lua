-- What each addon costs in a boss fight, from the game's own profiler (C_AddOnProfiler): one line per addon with its
-- average ms per frame, its worst frame and how many frames it took over 5, 10 and 50 ms. agent/wow_perf.py reads them.
local frame = CreateFrame("Frame")
local KEEP = 40
local before, started = {}, nil

local function metric(name, which)
    local m = Enum.AddOnProfilerMetric and Enum.AddOnProfilerMetric[which]
    local ok, v = pcall(C_AddOnProfiler.GetAddOnMetric, name, m)
    return ok and tonumber(v) or 0
end

local function each(fn)
    for i = 1, C_AddOns.GetNumAddOns() do
        if C_AddOns.IsAddOnLoaded(i) then fn((C_AddOns.GetAddOnInfo(i))) end
    end
end

local COUNTS = { "CountTimeOver5Ms", "CountTimeOver10Ms", "CountTimeOver50Ms" }

local function start()
    before, started = {}, GetTime()
    each(function(name)
        before[name] = {}
        for i, c in ipairs(COUNTS) do before[name][i] = metric(name, c) end
    end)
end

local function finish(name, difficulty, size, success)
    if not started then return end
    local lines = {}
    each(function(addon)
        local average = metric(addon, "EncounterAverageTime")
        if average > 0 then
            local n = {}
            for i, c in ipairs(COUNTS) do n[i] = metric(addon, c) - (before[addon] and before[addon][i] or 0) end
            lines[#lines + 1] = string.format("%s|%.4f|%.2f|%d|%d|%d", addon, average, metric(addon, "PeakTime"), n[1], n[2], n[3])
        end
    end)
    BArchPerfDB = BArchPerfDB or {}
    BArchPerfDB[#BArchPerfDB + 1] = { at = time(), boss = tostring(name), difficulty = difficulty, size = size, kill = success == 1,
        seconds = math.floor(GetTime() - started), fps = math.floor(GetFramerate()), addons = table.concat(lines, ";") }
    while #BArchPerfDB > KEEP do table.remove(BArchPerfDB, 1) end
    started = nil
end

frame:RegisterEvent("ENCOUNTER_START")
frame:RegisterEvent("ENCOUNTER_END")
frame:SetScript("OnEvent", function(_, event, _, name, difficulty, size, success)
    if not (C_AddOnProfiler and C_AddOnProfiler.IsEnabled and C_AddOnProfiler.IsEnabled()) then return end
    if event == "ENCOUNTER_START" then pcall(start) else pcall(finish, name, difficulty, size, success) end
end)
