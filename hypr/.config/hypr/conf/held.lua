-- BArch.held(): how many of Super, Ctrl and Alt are down right now. Dictation asks (voice/typist.py, through
-- `hyprctl repl`) before it types: with one of them down every letter of the text would be a shortcut.
-- A bind with `release` is not enough: it runs when its letter goes up, and Super may go up after it.
local KEYS = { [37] = true, [105] = true, [64] = true, [108] = true, [133] = true, [134] = true }   -- xkb keycodes

local down = {}

hl.on("input.keyboard.key", function(keycode, _, state)
    if KEYS[keycode] then down[keycode] = state ~= 0 or nil end
end)

BArch = BArch or {}
function BArch.held()
    local n = 0
    for _ in pairs(down) do n = n + 1 end
    return n
end
