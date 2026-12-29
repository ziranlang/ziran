local w, m, s, t = love.window, love.mouse, love.system, love.touch
local web = s.getOS() == "Web"

local function test(id, feature, fn)
    local ok, detail = pcall(fn)
    detail = ok and "" or tostring(detail):gsub("[\r\n\t]", " ")
    print("LOVE_CASE\t" .. id .. "\t" .. feature .. "\t" .. (ok and "pass" or "fail") .. "\t" .. detail)
end

local function wait_until(check)
    for _ = 1, 30 do
        if check() then return true end
        love.timer.sleep(0.025)
    end
    return false
end

local function cursor()
    local pixels = love.image.newImageData(16, 16)
    pixels:setPixel(1, 2, 1, 0, 0, 1)
    local before = m.getCursor()
    local image = m.newCursor(pixels, 1, 2)
    assert(image:type() == "Cursor" and image:getType() == "image")
    m.setCursor(image)
    assert(m.getCursor() == image)
    m.setVisible(false)
    assert(not m.isVisible())
    m.setVisible(true)
    m.setCursor(before)
    assert(m.getCursor() == before)
    assert(not pcall(m.newCursor, pixels, 16, 2))
end

test("platform-new-cursor", "love.mouse.newCursor", cursor)
test("platform-cursor-image", "CursorType/image", cursor)

test("platform-mouse-position", "love.mouse.setPosition", function()
    local x, y = m.getPosition()
    m.setPosition(11, 12)
    if web then
        assert(m.getX() == x and m.getY() == y)
    else
        assert(m.getX() == 11 and m.getY() == 12 and w.hasMouseFocus())
    end
    assert(not pcall(m.setPosition, 11))
end)

test("platform-mouse-x", "love.mouse.setX", function()
    local x, y = m.getPosition()
    m.setX(19)
    assert(m.getX() == (web and x or 19) and m.getY() == y)
end)

test("platform-mouse-y", "love.mouse.setY", function()
    local x, y = m.getPosition()
    m.setY(20)
    assert(m.getX() == x and m.getY() == (web and y or 20))
end)

local function clipboard()
    local saved = s.getClipboardText()
    s.setClipboardText("LÖVE 11.5 – clipboard\nnext line")
    local text = s.getClipboardText()
    s.setClipboardText(saved)
    assert(text == "LÖVE 11.5 – clipboard\nnext line", text)
end

test("platform-clipboard-read", "love.system.getClipboardText", clipboard)
test("platform-clipboard-write", "love.system.setClipboardText", clipboard)

local function power()
    local state, percent, seconds = s.getPowerInfo()
    local states = {unknown = true, nobattery = true, battery = true, charging = true, charged = true}
    assert(states[state], tostring(state))
    assert(percent == nil or (percent >= 0 and percent <= 100 and percent % 1 == 0))
    assert(seconds == nil or (state == "battery" and seconds >= 0 and seconds % 1 == 0))
    if state == "nobattery" then assert(percent == nil and seconds == nil) end
    return state
end

test("platform-power", "love.system.getPowerInfo", power)

local function battery_record(record, expected, capacity, duration)
    local state, percent, seconds = s.getPowerInfo(record)
    assert(state == expected, state)
    assert(percent == capacity, tostring(percent))
    assert(seconds == duration, tostring(seconds))
end

test("platform-no-battery", "PowerState/nobattery", function()
    -- RSB-4411 user manual, section 3.1.5.1, running on AC with no battery connected.
    -- https://ftp.emacinc.com/SBC/RSB-4411/Manual/RSB-4411_User_Manual_Ed.1.pdf#page=44
    battery_record([[POWER_SUPPLY_STATUS=Unknown
POWER_SUPPLY_PRESENT=0
POWER_SUPPLY_CAPACITY=0]], "nobattery", nil, nil)
end)

test("platform-charged", "PowerState/charged", function()
    -- HP battery uevent attached to https://github.com/i3/i3status/issues/169
    battery_record([[POWER_SUPPLY_STATUS=Full
POWER_SUPPLY_PRESENT=1
POWER_SUPPLY_CAPACITY=100]], "charged", 100, nil)
end)

test("platform-discharging", "PowerState/battery", function()
    -- BAT0 udevadm output from Sebastian Reichel's Linux Foundation talk.
    -- https://events19.linuxfoundation.org/wp-content/uploads/2017/12/power-supply_Sebastian-Reichel.pdf#page=5
    battery_record([[E: POWER_SUPPLY_CAPACITY=79
E: POWER_SUPPLY_ENERGY_NOW=12010000
E: POWER_SUPPLY_POWER_NOW=5890000
E: POWER_SUPPLY_STATUS=Discharging]], "battery", 79, 7340)
end)

test("platform-charging", "PowerState/charging", function()
    -- Pinebook Pro battery uevent attached to https://github.com/Alexays/Waybar/issues/966
    battery_record([[POWER_SUPPLY_TYPE=Battery
POWER_SUPPLY_CAPACITY=96
POWER_SUPPLY_STATUS=Charging
POWER_SUPPLY_PRESENT=1
POWER_SUPPLY_TIME_TO_EMPTY_NOW=0]], "charging", 96, nil)
end)

test("platform-unknown-power", "PowerState/unknown", function()
    -- ACPI BAT1 uevent reported at https://lkml.rescloud.iu.edu/2110.0/07436.html
    battery_record([[POWER_SUPPLY_TYPE=Battery
POWER_SUPPLY_STATUS=Unknown
POWER_SUPPLY_PRESENT=1
POWER_SUPPLY_CHARGE_NOW=4539000
POWER_SUPPLY_CAPACITY=100]], "unknown", 100, nil)
end)

test("platform-music", "love.system.hasBackgroundMusic", function()
    assert(s.hasBackgroundMusic() == false)
end)

test("platform-url", "love.system.openURL", function()
    assert(s.openURL("") == false and s.openURL("--unrecognized-option") == false)
    assert(s.openURL("https:") == false)
    assert(not pcall(s.openURL, {}))
end)

test("platform-vibrate", "love.system.vibrate", function()
    assert(s.vibrate(0) == nil)
    assert(not pcall(s.vibrate, -1))
end)

local function touch_state(check)
    assert(#t.getTouches() == 0)
    if web then
        print("LOVE_TOUCH_BEGIN")
        love.event.pump()
        local touches = t.getTouches()
        local ok, detail = pcall(function() assert(#touches == 1); check(touches[1]) end)
        print("LOVE_TOUCH_END")
        love.event.pump()
        love.event.clear()
        assert(ok, detail)
        assert(#t.getTouches() == 0)
        assert(not pcall(t.getPosition, touches[1]))
    else
        assert(not pcall(t.getPosition, "4294967295"))
        assert(not pcall(t.getPressure, "4294967295"))
    end
end

test("platform-touch-position", "love.touch.getPosition", function()
    touch_state(function(id)
        local x, y = t.getPosition(id)
        local width, height = love.graphics.getDimensions()
        assert(math.abs(x - width / 2) <= 1 and math.abs(y - height / 2) <= 1)
    end)
end)

test("platform-touch-pressure", "love.touch.getPressure", function()
    touch_state(function(id) assert(t.getPressure(id) == 0.75) end)
end)

test("platform-touch-list", "love.touch.getTouches", function()
    touch_state(function(id) assert(t.getTouches()[1] == id and t.isDown(id)) end)
end)

local orientations = {landscape = true, landscapeflipped = true, portrait = true,
                      portraitflipped = true, unknown = true}

local function orientation(expected)
    if web and expected then
        print("LOVE_ORIENTATION " .. expected)
        assert(wait_until(function() return w.getDisplayOrientation(1) == expected end),
               w.getDisplayOrientation(1))
    end
    local value = w.getDisplayOrientation(1)
    local width, height = w.getDesktopDimensions(1)
    assert(orientations[value])
    if value:sub(1, 8) == "portrait" then assert(height >= width) end
    if value:sub(1, 9) == "landscape" then assert(width >= height) end
end

test("platform-display-count", "love.window.getDisplayCount", function()
    local count = w.getDisplayCount()
    assert(count >= 1 and count % 1 == 0)
    assert(not pcall(w.getDisplayName, count + 1))
end)

test("platform-display-name", "love.window.getDisplayName", function()
    for i = 1, w.getDisplayCount() do assert(#w.getDisplayName(i) > 0) end
end)

test("platform-display-orientation", "love.window.getDisplayOrientation", function() orientation() end)
test("platform-landscape", "DisplayOrientation/landscape", function() orientation("landscape") end)
test("platform-landscape-flipped", "DisplayOrientation/landscapeflipped", function() orientation("landscapeflipped") end)
test("platform-portrait", "DisplayOrientation/portrait", function() orientation("portrait") end)
test("platform-portrait-flipped", "DisplayOrientation/portraitflipped", function()
    orientation("portraitflipped")
    if web then orientation("landscape") end
end)
test("platform-unknown-orientation", "DisplayOrientation/unknown", function()
    orientation()
    if not web then
        local value = w.getDisplayOrientation(1)
        assert(value == "unknown", value)
    end
end)

test("platform-fullscreen-modes", "love.window.getFullscreenModes", function()
    for i = 1, w.getDisplayCount() do
        local width, height = w.getDesktopDimensions(i)
        local mode_exists, seen = false, {}
        for _, mode in ipairs(w.getFullscreenModes(i)) do
            local key = mode.width .. "x" .. mode.height
            assert(mode.width >= 1 and mode.height >= 1 and not seen[key])
            seen[key] = true
            mode_exists = mode_exists or (mode.width == width and mode.height == height)
        end
        assert(mode_exists)
    end
end)

local function fullscreen_type(name)
    assert(w.setFullscreen(false, name))
    local enabled, mode = w.getFullscreen()
    assert(not enabled and mode == "exclusive")
    if web then assert(not w.setFullscreen(true, name)) end
    assert(w.setFullscreen(false, "desktop"))
end

test("platform-exclusive", "FullscreenType/exclusive", function() fullscreen_type("exclusive") end)
test("platform-normal", "FullscreenType/normal", function() fullscreen_type("normal") end)

local function dialog(kind)
    assert(w.showMessageBox("LÖVE coverage dialog", "Choose the second action.",
                            {"First", "Second", escapebutton = 2}, kind) == 2)
end

test("domain-MessageBoxType", "MessageBoxType", function()
    for _, kind in ipairs({"info", "warning", "error"}) do dialog(kind) end
    assert(not pcall(w.showMessageBox, "Title", "Message", {"Close"}, "notice"))
end)
test("platform-show-dialog", "love.window.showMessageBox", function()
    assert(not pcall(w.showMessageBox, "Title", "Message", {}))
    assert(not pcall(w.showMessageBox, "Title", "Message", "invalid"))
    dialog("info")
end)
test("platform-dialog-info", "MessageBoxType/info", function() dialog("info") end)
test("platform-dialog-warning", "MessageBoxType/warning", function() dialog("warning") end)
test("platform-dialog-error", "MessageBoxType/error", function() dialog("error") end)

local function icon()
    local image = love.image.newImageData(16, 16)
    image:setPixel(0, 0, 0, 0, 1, 1)
    assert(w.setIcon(image))
    assert(w.getIcon() == image)
    local r, g, b, a = w.getIcon():getPixel(0, 0)
    assert(r == 0 and g == 0 and b == 1 and a == 1)
end

test("platform-set-icon", "love.window.setIcon", icon)
test("platform-get-icon", "love.window.getIcon", icon)

local function position()
    local x, y, display = w.getPosition()
    assert(display >= 1 and display <= w.getDisplayCount())
    w.setPosition(35, 37, display)
    if not web then
        wait_until(function()
            local current_x, current_y = w.getPosition()
            return current_x == 35 and current_y == 37
        end)
    end
    local moved_x, moved_y, moved_display = w.getPosition()
    w.setPosition(x, y, display)
    assert(moved_display == display)
    if web then
        assert(moved_x == x and moved_y == y)
    else
        assert(moved_x == 35 and moved_y == 37, moved_x .. ", " .. moved_y)
    end
end

test("platform-set-position", "love.window.setPosition", position)
test("platform-get-position", "love.window.getPosition", position)

test("platform-mouse-focus", "love.window.hasMouseFocus", function()
    if web then
        assert(type(w.hasMouseFocus()) == "boolean")
    else
        m.setPosition(12, 14)
        assert(w.hasMouseFocus())
        m.setPosition(-12, -14)
        assert(not w.hasMouseFocus())
        m.setPosition(12, 14)
    end
end)

test("platform-visible", "love.window.isVisible", function()
    assert(w.isOpen() and w.isVisible())
end)

local function window_transition(action, check_state)
    local width, height, flags = w.getMode()
    assert(w.setMode(width, height, {resizable = true}))
    w.restore()
    local function check()
        love.event.pump()
        return check_state()
    end
    action()
    local changed
    if web then
        changed = w.isVisible() and not check()
    else
        changed = wait_until(check)
    end
    w.restore()
    local restored = wait_until(function()
        love.event.pump()
        return w.isVisible() and not w.isMaximized() and not w.isMinimized()
    end)
    assert(w.setMode(width, height, flags))
    assert(changed and restored)
end

test("platform-maximize", "love.window.maximize", function()
    window_transition(w.maximize, w.isMaximized)
end)
test("platform-is-maximized", "love.window.isMaximized", function()
    window_transition(w.maximize, w.isMaximized)
end)
test("platform-minimize", "love.window.minimize", function()
    window_transition(w.minimize, function() return w.isMinimized() and not w.isVisible() end)
end)
test("platform-is-minimized", "love.window.isMinimized", function()
    window_transition(w.minimize, w.isMinimized)
end)
test("platform-restore", "love.window.restore", function()
    window_transition(w.minimize, w.isMinimized)
end)

test("platform-attention", "love.window.requestAttention", function()
    local width, height = w.getDimensions()
    local title = w.getTitle()
    w.setTitle("LÖVE coverage attention")
    if not web then
        local lost_focus = wait_until(function()
            love.event.pump()
            return not w.hasFocus()
        end)
        if not lost_focus then w.setTitle(title) end
        assert(lost_focus, "attention fixture could not move focus to its second window")
    end
    w.requestAttention(true)
    if not web then love.timer.sleep(0.25) end
    w.setTitle(title)
    local next_width, next_height = w.getDimensions()
    assert(w.isOpen() and w.isVisible() and width == next_width and height == next_height)
end)

local function display_sleep()
    w.setDisplaySleepEnabled(false)
    local inhibited = not w.isDisplaySleepEnabled()
    w.setDisplaySleepEnabled(true)
    assert(wait_until(w.isDisplaySleepEnabled))
    if not web then assert(inhibited) end
end

test("platform-sleep", "love.window.setDisplaySleepEnabled", display_sleep)
test("platform-sleep-state", "love.window.isDisplaySleepEnabled", display_sleep)

test("platform-vsync", "love.window.setVSync", function()
    local before = w.getVSync()
    w.setVSync(false)
    local disabled = w.getVSync()
    w.setVSync(1)
    local enabled = w.getVSync()
    w.setVSync(before)
    assert(disabled == 0 and enabled == 1, tostring(disabled) .. ", " .. tostring(enabled))
end)

test("platform-error-handler", "love.errorhandler", function()
    love.event.pump()
    love.event.clear()
    local step = love.errorhandler("coverage error screen")
    assert(type(step) == "function", "error handler did not return a frame function")
    local screenshot
    love.graphics.captureScreenshot(function(image) screenshot = image end)
    assert(step() == nil, "error screen exited before drawing")
    assert(screenshot, "error screen did not present a screenshot")
    local red, green, blue = screenshot:getPixel(1, 1)
    assert(math.abs(red * 255 - 89) <= 1 and math.abs(green * 255 - 157) <= 1 and
           math.abs(blue * 255 - 220) <= 1, string.format("error screen RGB %g %g %g", red, green, blue))
    love.event.push("keypressed", "escape")
    assert(step() == 1, "error screen did not exit on Escape")
end)
