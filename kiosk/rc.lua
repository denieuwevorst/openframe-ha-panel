dofile("/etc/xdg/luakit/rc.lua")

local window = require "window"

local function enter_kiosk(w)
    w.win.fullscreen = true
    w.win:add_signal("property::fullscreen", function(win)
        if not win.fullscreen then
            win.fullscreen = true
        end
    end)
end

window.add_signal("init", enter_kiosk)

-- The system configuration opens the startup window before this wrapper
-- returns, so apply the setting to an already-created window as well.
for _, w in pairs(window.bywidget) do
    enter_kiosk(w)
end
