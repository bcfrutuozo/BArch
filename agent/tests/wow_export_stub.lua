-- The game as BArchExport/Collection.lua sees it, enough to run it outside: test_wow_collection.py reads what it leaves.
-- luajit wow_export_stub.lua Collection.lua
local timers, handler = {}, nil
local NOW = 1000000
function time() return NOW end
C_Timer = { After = function(s, fn) timers[#timers + 1] = fn end }
function CreateFrame() return { RegisterEvent = function() end, SetScript = function(_, _, fn) handler = fn end } end
SlashCmdList = {}
function InCombatLockdown() return false end
function IsInInstance() return false end
function GetInstanceInfo() return "Nagrand Arena", "arena", 0 end
local log = false
C_CVar = { GetCVar = function() return "0" end, SetCVar = function() end }
function LoggingCombat(on) if on ~= nil then log = on end return log end
function GetRealmName() return "Area 52" end
function UnitName() return "Tester" end
function UnitClass() return "Paladin", "PALADIN" end
function UnitLevel() return 90 end
function UnitFactionGroup() return "Alliance" end
function RequestRaidInfo() end
C_DateAndTime = { GetSecondsUntilWeeklyReset = function() return 5000 end }
function GetNumSavedInstances() return 2 end
function GetSavedInstanceInfo(i)
    if i == 1 then return "Icecrown Citadel", 1, 4000, 6, true, false, 0, true, 25, "25 Player (Heroic)", 2, 1 end
    return "Old Place", 2, 0, 6, false, false, 0, true, 25, "Normal", 2, 1
end
function GetSavedInstanceEncounterInfo(_, b) return b == 1 and "Lord \"Marrow\"" or "The Lich King", 0, b == 2 end
function GetNumSavedWorldBosses() return 1 end
function GetSavedWorldBossInfo() return "Big Boss", 7, 4000 end
C_WeeklyRewards = { GetActivities = function() return { { type = 3, index = 1, threshold = 2, progress = 2, level = 15, id = 1 }, { type = 3, index = 2, threshold = 4, progress = 2, level = 0, id = 2 } } end,
    GetExampleRewardItemHyperlinks = function() return "link" end, HasAvailableRewards = function() return false end }
C_Item = { GetDetailedItemLevelInfo = function() return 700 end }
C_MythicPlus = { GetOwnedKeystoneLevel = function() return 12 end, GetOwnedKeystoneChallengeMapID = function() return 5 end, RequestMapInfo = function() end }
C_ChallengeMode = { GetMapUIInfo = function() return "Some Dungeon", 5 end }
Enum = { QuestFrequency = { Default = 0, Daily = 1, Weekly = 2 } }
C_QuestLog = { GetNumQuestLogEntries = function() return 2 end, ReadyForTurnIn = function() return false end,
    GetInfo = function(i) return { title = i == 1 and "Weekly thing" or "Other", questID = i, frequency = i == 1 and 2 or 0, isHeader = false, isHidden = false } end,
    GetQuestObjectives = function() return { { text = "0/3 things\ndone", finished = false } } end }
C_CurrencyInfo = { GetCurrencyListSize = function() error("changed by a patch") end }
C_MountJournal = { GetMountIDs = function() local t = {} for i = 1, 200 do t[i] = i end return t end,
    GetMountInfoByID = function(id) return "Mount " .. id, id + 1000, 1, false, true, id == 1 and 1 or 3, false, id == 2, id == 2 and 0 or nil, id == 3, id > 4 end,
    GetMountInfoExtraByID = function(id) return 1, "", "|cFFFFD200Drop: |rThe Lich King|n|cFFFFD200Zone: |rIcecrown Citadel" end }
function EJ_GetCurrentTier() return 3 end
function EJ_GetNumTiers() return 3 end
local tier = 3
function EJ_SelectTier(t) tier = t end
function EJ_GetInstanceByIndex(i, raid) if i == 1 and raid and tier == 1 then return 9, "Icecrown Citadel" end end
function GetCategoryList() return { 1 } end
function GetCategoryInfo() return "General" end
function GetCategoryNumAchievements() return 3 end
function GetAchievementInfo(_, i) return i, "Achievement " .. i, 10, i == 3, 0, 0, 0, "About", 0, 1, i == 1 and "Title: X" or "", false end
function GetAchievementNumCriteria(id) return id == 1 and 2 or 1 end
function GetAchievementCriteriaInfo(id, i) if id == 1 then return "Part " .. i, 0, i == 1, 0, 1 end return "Kills", 0, false, 10, 100 end

dofile(arg[1])
handler(nil, "PLAYER_ENTERING_WORLD")
for _ = 1, 500 do
    local now = timers
    timers = {}
    for _, fn in ipairs(now) do fn() end
    if #timers == 0 then break end
end
handler(nil, "QUEST_TURNED_IN", 1)
handler(nil, "PLAYER_LOGOUT")

local function write(v, pad)
    if type(v) ~= "table" then return type(v) == "string" and string.format("%q", v):gsub("\\\n", "\\n") or tostring(v) end
    local out = { "{\n" }
    if #v > 0 then for i, x in ipairs(v) do out[#out + 1] = pad .. write(x, pad) .. ", -- [" .. i .. "]\n" end
    else for k, x in pairs(v) do out[#out + 1] = pad .. '["' .. k .. '"] = ' .. write(x, pad) .. ",\n" end end
    return table.concat(out) .. pad .. "}"
end
print("\nBArchCollectionDB = " .. write(BArchCollectionDB, ""))
print("LoggedCombat = " .. tostring(log))
