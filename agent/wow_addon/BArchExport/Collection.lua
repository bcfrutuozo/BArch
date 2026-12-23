-- BArch Export, second part: what BArch Armory's Collection and My week tabs show (agent/wow_collection.py): the mounts missing,
-- the achievements nearly done, and of each character the raids and bosses already done this week, the Great Vault, the keystone,
-- the weekly quests and the capped currencies. Kept in BArchCollectionDB, which the game writes at /reload and at logout.
-- It also turns the combat log on inside raids, Mythic+ and arenas, and off again if it was off. It only reads: nothing is pressed.
local frame = CreateFrame("Frame")
local logging, scanning, scanned, waiting = false, false, false, false
local weekly = {}                                    -- the weekly quests in the log: [id] = title
local NEAR = 0.4                                     -- an achievement this far along is kept

local function db()
    BArchCollectionDB = BArchCollectionDB or {}
    local d = BArchCollectionDB
    d.characters = d.characters or {}
    return d
end

local function me()
    local d, key = db(), GetRealmName() .. "/" .. UnitName("player")
    d.characters[key] = d.characters[key] or {}
    return d.characters[key]
end

-- one part failing (an API the patch changed) does not take the others with it
local function part(name, fn, ...)
    local ok, err = pcall(fn, ...)
    local d = db()
    d.errors = d.errors or {}
    d.errors[name] = not ok and tostring(err) or nil
end

local function lockouts(c)
    local out = {}
    for i = 1, GetNumSavedInstances() do
        local name, _, reset, difficulty, locked, extended, _, raid, _, level, bosses = GetSavedInstanceInfo(i)
        if name and locked and reset and reset > 0 then
            local dead = {}
            for b = 1, bosses or 0 do
                local boss, _, killed = GetSavedInstanceEncounterInfo(i, b)
                if boss and killed then dead[#dead + 1] = boss end
            end
            out[#out + 1] = { name = name, reset = time() + reset, difficulty = difficulty, level = level, raid = raid and true or false,
                extended = extended and true or false, bosses = bosses or 0, dead = dead }
        end
    end
    for i = 1, GetNumSavedWorldBosses and GetNumSavedWorldBosses() or 0 do
        local name, _, reset = GetSavedWorldBossInfo(i)
        if name and reset then out[#out + 1] = { name = name, reset = time() + reset, world = true, raid = false, bosses = 1, dead = { name } } end
    end
    c.lockouts = out
end

local function vault(c)
    local out = {}
    for _, a in ipairs(C_WeeklyRewards.GetActivities() or {}) do
        local one = { type = a.type, index = a.index, threshold = a.threshold, progress = a.progress, level = a.level }
        if a.progress >= a.threshold and C_WeeklyRewards.GetExampleRewardItemHyperlinks then
            local link = C_WeeklyRewards.GetExampleRewardItemHyperlinks(a.id)
            one.ilvl = link and C_Item.GetDetailedItemLevelInfo(link) or nil
        end
        out[#out + 1] = one
    end
    if #out > 0 then c.vault = out end               -- not answered yet right after the login
    c.waiting = C_WeeklyRewards.HasAvailableRewards() and true or false
end

local function keystone(c)
    local level, map = C_MythicPlus.GetOwnedKeystoneLevel(), C_MythicPlus.GetOwnedKeystoneChallengeMapID()
    c.key = level and map and { level = level, name = (C_ChallengeMode.GetMapUIInfo(map)) } or nil
end

local function quests(c)
    local open = {}
    for i = 1, C_QuestLog.GetNumQuestLogEntries() do
        local q = C_QuestLog.GetInfo(i)
        if q and not q.isHeader and not q.isHidden and q.frequency == Enum.QuestFrequency.Weekly then
            local todo = {}
            for _, o in ipairs(C_QuestLog.GetQuestObjectives(q.questID) or {}) do
                if o.text and not o.finished then todo[#todo + 1] = o.text end
            end
            weekly[q.questID] = q.title
            open[#open + 1] = { name = q.title, todo = todo, ready = C_QuestLog.ReadyForTurnIn(q.questID) and true or false }
        end
    end
    c.quests = open
end

local function currencies(c)
    local out = {}
    for i = 1, C_CurrencyInfo.GetCurrencyListSize() do
        local k = C_CurrencyInfo.GetCurrencyListInfo(i)
        if k and not k.isHeader then
            local week, season = k.maxWeeklyQuantity or 0, k.useTotalEarnedForMaxQty and k.maxQuantity or 0
            if week > 0 or season > 0 then
                out[#out + 1] = { name = k.name, have = k.quantity, earned = week > 0 and (k.quantityEarnedThisWeek or 0) or (k.totalEarned or 0),
                    cap = week > 0 and week or season, weekly = week > 0 }
            end
        end
    end
    c.currencies = out
end

local function character()
    waiting = false
    if InCombatLockdown() then return end
    local c = me()
    local reset = time() + C_DateAndTime.GetSecondsUntilWeeklyReset()
    if not c.reset or time() >= c.reset then c.done = {} end           -- another week: what was handed in is gone
    c.reset, c.at = reset, time()
    c.class, c.level, c.faction = select(2, UnitClass("player")), UnitLevel("player"), UnitFactionGroup("player")
    part("lockouts", lockouts, c)
    part("vault", vault, c)
    part("keystone", keystone, c)
    part("quests", quests, c)
    part("currencies", currencies, c)
end

local function soon()
    if waiting then return end
    waiting = true
    C_Timer.After(30, character)                      -- the quest log speaks all the time: once each half a minute is enough
end

-- ---- the account: mounts and achievements, once a session, a little at each frame ----

local function mounts(rest)
    local out, have = {}, 0
    for n, id in ipairs(C_MountJournal.GetMountIDs()) do
        local name, spell, _, _, _, kind, _, _, faction, hidden, collected = C_MountJournal.GetMountInfoByID(id)
        if collected then
            have = have + 1
        elseif name and (not hidden or faction) then
            local _, _, source = C_MountJournal.GetMountInfoExtraByID(id)
            out[#out + 1] = { id = id, name = name, spell = spell, kind = kind, faction = faction, source = source }
        end
        if n % 60 == 0 then rest() end
    end
    local d = db()
    d.mounts, d.mountsHave = out, have
end

-- the raids and dungeons by their names, to know which mounts come from one; the journal is left where it was
local function instances(rest)
    local out, was = {}, EJ_GetCurrentTier()
    for tier = 1, EJ_GetNumTiers() do
        EJ_SelectTier(tier)
        for _, raid in ipairs({ true, false }) do
            for i = 1, 60 do
                local id, name = EJ_GetInstanceByIndex(i, raid)
                if not id then break end
                out[#out + 1] = { name = name, raid = raid, tier = tier }
            end
        end
    end
    if was then EJ_SelectTier(was) end
    db().instances = out
    rest()
end

local function progress(id)
    local n = GetAchievementNumCriteria(id) or 0
    local sum, missing = 0, {}
    for i = 1, n do
        local ok, text, _, done, quantity, wanted = pcall(GetAchievementCriteriaInfo, id, i)
        if ok then
            local share = done and 1 or (wanted and wanted > 0) and math.min(1, (quantity or 0) / wanted) or 0
            sum = sum + share
            if not done and #missing < 8 then
                missing[#missing + 1] = (text or "") .. (wanted and wanted > 1 and " (" .. (quantity or 0) .. "/" .. wanted .. ")" or "")
            end
        end
    end
    return n > 0 and sum / n or 0, missing, n
end

local function achievements(rest)
    local out, seen = {}, 0
    for _, category in ipairs(GetCategoryList()) do
        local title = GetCategoryInfo(category)
        for i = 1, (GetCategoryNumAchievements(category)) or 0 do
            local ok, id, name, points, done, _, _, _, about, _, _, reward, guild = pcall(GetAchievementInfo, category, i)
            if ok and id and not done and not guild then
                local far, missing, parts = progress(id)
                if far >= NEAR then
                    out[#out + 1] = { id = id, name = name, points = points, about = about, reward = reward ~= "" and reward or nil, category = title,
                        progress = far, parts = parts, missing = missing }
                end
            end
            seen = seen + 1
            if seen % 40 == 0 then rest() end
        end
    end
    db().achievements = out
end

-- runs fn a slice at a time: rest() gives the frame back, and waits while there is a fight
local function slowly(fn)
    local job = coroutine.create(fn)
    local function step()
        if InCombatLockdown() then C_Timer.After(5, step) return end
        local ok, err = coroutine.resume(job, coroutine.yield)
        if not ok then
            db().errors = db().errors or {}
            db().errors.account = tostring(err)
            scanning = false
        elseif coroutine.status(job) ~= "dead" then
            C_Timer.After(0, step)
        end
    end
    step()
end

local function account(told)
    if scanning then return end
    scanning = true
    slowly(function(rest)
        mounts(rest)
        instances(rest)
        achievements(rest)
        local d = db()
        d.at, scanning, scanned = time(), false, true
        if d.errors then d.errors.account = nil end
        if told then print("BArch Export: " .. #d.mounts .. " mounts missing, " .. #d.achievements .. " achievements nearly done. /reload writes it to the disk.") end
    end)
end

-- ---- the combat log, on by itself where it is worth reading ----

local function combatlog()
    local _, kind, difficulty = GetInstanceInfo()
    local wanted = kind == "raid" or kind == "arena" or (kind == "party" and (difficulty == 8 or difficulty == 23))   -- Mythic+ and Mythic
    if wanted and not LoggingCombat() then
        logging = true
        LoggingCombat(true)
        print("BArch Export: combat log on.")
    elseif not wanted and logging then
        logging = false
        LoggingCombat(false)
    end
end

for _, event in ipairs({ "PLAYER_ENTERING_WORLD", "UPDATE_INSTANCE_INFO", "WEEKLY_REWARDS_UPDATE", "ENCOUNTER_END", "BOSS_KILL", "QUEST_TURNED_IN",
        "CHALLENGE_MODE_COMPLETED", "CURRENCY_DISPLAY_UPDATE", "QUEST_LOG_UPDATE", "CHALLENGE_MODE_START", "PLAYER_LOGOUT" }) do
    pcall(frame.RegisterEvent, frame, event)
end
frame:SetScript("OnEvent", function(_, event, id)
    if event == "PLAYER_ENTERING_WORLD" then
        C_Timer.After(1, function() part("combatlog", combatlog) end)
        RequestRaidInfo()                                              -- answers with UPDATE_INSTANCE_INFO
        if C_MythicPlus.RequestMapInfo then C_MythicPlus.RequestMapInfo() end
        soon()
        if not scanned and not IsInInstance() then
            C_Timer.After(20, function() if not scanned and not IsInInstance() then account(false) end end)
        end
    elseif event == "CHALLENGE_MODE_START" then
        part("combatlog", combatlog)
    elseif event == "ENCOUNTER_END" or event == "BOSS_KILL" then
        C_Timer.After(5, RequestRaidInfo)
    elseif event == "QUEST_TURNED_IN" then
        if weekly[id] then
            local c = me()
            c.done = c.done or {}
            c.done[#c.done + 1] = weekly[id]
            weekly[id] = nil
        end
        soon()
    elseif event == "PLAYER_LOGOUT" then
        character()
    else
        soon()
    end
end)

SLASH_BARCHEXPORT1 = "/barchexport"
SlashCmdList.BARCHEXPORT = function() character() account(true) end
