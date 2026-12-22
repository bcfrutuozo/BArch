-- Super tapped twice, quickly: the bar comes in front of everything, a fullscreen game included, and
-- takes the focus until a click on the window below (quickshell/peek/Peek.qml).
--
-- The taps are counted from the key event, not from a bind: Hyprland does not run a bind on Super while
-- another key is held (walking in a game). The release of the second tap shows the bar, so Super, Super+T
-- is still Super+T. A key pressed in between starts over; one already held or let go does not matter.
local WINDOW = 400      -- ms, from the first press to the second
local SUPER_L = 133     -- xkb keycode
local PRESSED = 1

-- The event also comes on the lock screen (a bind would not): nothing happens there
local show = [[qs -p ~/.config/quickshell/lock ipc call lock state 2>/dev/null | grep -q '"locked":true' ]]
    .. [[|| qs ipc call peek set true]]

-- Default true: the bar would stay drawn over the game after going back to its own layer
hl.config({ layers = { allow_new_top_layers_over_existing_fullscreen = false } })

local taps, first = 0, 0

local function reset() taps = 0 end

hl.on("input.keyboard.key", function(keycode, time, state)
    if keycode ~= SUPER_L then
        if state == PRESSED then reset() end
    elseif state == PRESSED then
        if taps == 1 and time - first <= WINDOW then
            taps = 2
        else
            taps, first = 1, time
        end
    elseif taps == 2 then
        reset()
        hl.exec_cmd(show)
    end
end)

-- Does nothing itself: it puts the double tap in the shortcut sheet
hl.bind("SUPER + Super_L", function() end, { non_consuming = true, description = "Apps|Bar in Front (tap Super twice)" })

-- The mouse has no such event: its Super binds (move, resize, workspaces) start the count over themselves
for _, button in ipairs({ "mouse:272", "mouse:273", "mouse:274", "mouse_up", "mouse_down" }) do
    hl.bind("SUPER + " .. button, reset, { non_consuming = true, description = "Hidden|Bar in front: start the count over" })
end
