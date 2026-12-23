-- BArch Export: asks the SimulationCraft addon for its text (what /simc shows) by itself and keeps it in the saved
-- variables, which the game writes at /reload and at logout; agent/wow_sim.py reads that file. Nothing is sent: an addon cannot.
-- /barch hands it over now: it reads the character and reloads the interface, and an open Armory follows the file.
local frame = CreateFrame("Frame")
local waiting = false

local function capture(field)
    waiting = false
    if InCombatLockdown() or not (SimulationcraftAPI and SimulationcraftAPI.GetSimcProfile) then return end
    BArchExportDB = BArchExportDB or {}
    local ok, text = pcall(SimulationcraftAPI.GetSimcProfile, SimulationcraftAPI, false, false, false)
    if not ok or type(text) ~= "string" then
        BArchExportDB.error = tostring(text)
        return
    end
    local index = C_SpecializationInfo.GetSpecialization()
    local spec = index and C_SpecializationInfo.GetSpecializationInfo(index)
    if not spec then return end
    local key = GetRealmName() .. "/" .. UnitName("player") .. "/" .. spec
    BArchExportDB.error = nil
    BArchExportDB[key] = BArchExportDB[key] or {}
    BArchExportDB[key].at = time()
    BArchExportDB[key][field] = text
    if field == "text" then                                   -- the ratings as the character has them, for the Armory's sheet
        BArchExportDB[key].stats = table.concat({ GetCombatRating(CR_CRIT_MELEE or 9), GetCombatRating(CR_HASTE_MELEE or 18), GetCombatRating(CR_MASTERY or 26),
            GetCombatRating(CR_VERSATILITY_DAMAGE_DONE or 29) }, "/")
    end
    return true
end

local function soon()
    if waiting then return end
    waiting = true
    C_Timer.After(8, function() capture("text") end)          -- a looting spree is one capture
end

for _, event in ipairs({ "PLAYER_ENTERING_WORLD", "PLAYER_REGEN_ENABLED", "PLAYER_EQUIPMENT_CHANGED", "BAG_UPDATE_DELAYED",
        "TRAIT_CONFIG_UPDATED", "ACTIVE_PLAYER_SPECIALIZATION_CHANGED", "BANKFRAME_OPENED", "PLAYER_LOGOUT" }) do
    pcall(frame.RegisterEvent, frame, event)
end
frame:SetScript("OnEvent", function(_, event)
    if event == "BANKFRAME_OPENED" then
        C_Timer.After(2, function() capture("bank") end)      -- the bank's items are only readable while it is open
    elseif event == "PLAYER_LOGOUT" then
        capture("text")
    else
        soon()
    end
end)

SLASH_BARCHARMORY1 = "/barch"
SlashCmdList.BARCHARMORY = function()
    if InCombatLockdown() then print("BArch Export: not in combat.") return end
    if not capture("text") then print("BArch Export: the Simulationcraft addon gave nothing.") return end
    ReloadUI()
end
