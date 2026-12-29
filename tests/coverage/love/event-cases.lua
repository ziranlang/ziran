-- Exercise the public loop and handler API, including the same queued events a
-- game can emit itself. No physical input device is required on either host.
local function test(id, feature, fn)
    local ok, detail = pcall(fn)
    detail = ok and "" or tostring(detail):gsub("[\r\n\t]", " ")
    print("LOVE_CASE\t" .. id .. "\t" .. feature .. "\t" .. (ok and "pass" or "fail") .. "\t" .. detail)
end

local settings, loaded, step
love.conf = function(config)
    settings = {config.version, config.window.width, config.window.height, config.modules.event}
    config.window.width = 144
    config.window.height = 96
    config.window.title = "Event fixture"
end
love.load = function(game, raw)
    loaded = {game = game, raw = raw}
end
local original = arg
arg = {[-1] = "ziran", [0] = "game", "one", "two"}
test("run-returns-frame", "love.run", function()
    step = love.run()
    assert(type(step) == "function")
end)
test("conf-window", "love.conf", function()
    assert(settings[1] == "11.5" and settings[2] == 800 and settings[3] == 600 and settings[4])
    local w, h = love.graphics.getDimensions()
    assert(w == 144 and h == 96 and love.window.getTitle() == "Event fixture")
end)
test("load-arguments", "love.load", function()
    assert(loaded.raw == arg and loaded.game ~= arg)
    assert(loaded.game[0] == nil and loaded.game[1] == "one" and loaded.game[2] == "two")
end)
arg = original
love.conf, love.load = nil, nil

local function frame()
    love.event.clear()
    local order, elapsed = "", nil
    love.update = function(dt) order = order .. "u"; elapsed = dt end
    love.draw = function() order = order .. "d" end
    local result = step()
    love.update, love.draw = nil, nil
    assert(result == nil)
    return order, elapsed
end
test("update-delta", "love.update", function()
    local order, elapsed = frame()
    assert(order == "ud" and elapsed >= 0 and elapsed == love.timer.getDelta())
end)
test("draw-after-update", "love.draw", function()
    assert(frame() == "ud" and frame() == "ud")
end)
test("pump-preserves-pending", "love.event.pump", function()
    love.event.clear()
    love.event.push("textinput", "é")
    love.event.pump()
    local name, text = love.event.poll()()
    assert(name == "textinput" and text == "é")
end)
test("quit-veto", "love.quit", function()
    love.event.clear()
    local calls = 0
    love.quit = function() calls = calls + 1; return calls == 1 end
    love.event.quit(4)
    love.event.quit(9)
    local result = step()
    love.quit = nil
    assert(calls == 2 and result == 9)
end)
test("event-quit-default-status", "Event/quit", function()
    love.event.clear()
    love.event.quit()
    assert(step() == 0)
end)
test("event-dispatch-overrides", "love.run", function()
    love.event.clear()
    local value
    love.handlers.coverage = function(a, b, c) value = {a, b, c} end
    love.event.push("coverage", "first", nil, false)
    love.event.quit(17)
    assert(step() == 17 and value[1] == "first" and value[2] == nil and value[3] == false)
    love.createhandlers()
    local ok, detail = pcall(function() return love.handlers.coverage end)
    assert(not ok and string.find(detail, "Unknown event: coverage", 1, true))
end)

-- Opaque arguments are checked for identity, without claiming device support.
local object = {}
local function queued(name, ...)
    local expected, count = {...}, select("#", ...)
    local actual, received
    love[name] = function(...) actual, received = {...}, select("#", ...) end
    love.event.clear()
    love.event.push(name, ...)
    love.event.quit(23)
    local result = step()
    love[name] = nil
    assert(result == 23 and received == count)
    for i = 1, count do assert(actual[i] == expected[i], "argument " .. i) end
end

local function callback(name, count)
    local handler = love.handlers[name]
    assert(select("#", handler()) == 0)
    love[name] = function(...) return select("#", ...), ... end
    local result = {handler(1, false, 3, 4, 5, 6, 7)}
    love[name] = function(...) return select("#", ...), ... end
    local padded = {handler(1)}
    love[name] = nil
    assert(result[1] == count and result[count + 2] == nil)
    for i = 1, count do
        if i == 2 then assert(result[i + 1] == false) else assert(result[i + 1] == i) end
    end
    assert(padded[1] == count and padded[2] == 1 and padded[3] == nil)
end

test("callback-lowmemory", "love.lowmemory", function()
    local calls = 0
    love.lowmemory = function(...) assert(select("#", ...) == 0); calls = calls + 1; return 1 end
    local count = select("#", love.handlers.lowmemory(1))
    love.lowmemory = nil
    assert(count == 0 and calls == 1)
end)
test("callback-rotation", "love.displayrotated", function()
    queued("displayrotated", 2, "portrait")
end)

test("queued-keypressed", "Event/keypressed", function()
    queued("keypressed", "a", "q", false)
end)
test("callback-keypressed", "love.keypressed", function()
    callback("keypressed", 3)
end)

test("queued-keyreleased", "Event/keyreleased", function()
    queued("keyreleased", "a", "q")
end)
test("callback-keyreleased", "love.keyreleased", function()
    callback("keyreleased", 2)
end)

test("queued-textinput", "Event/textinput", function()
    queued("textinput", "Å")
end)
test("callback-textinput", "love.textinput", function()
    callback("textinput", 1)
end)

test("queued-textedited", "Event/textedited", function()
    queued("textedited", "かな", 1, 2)
end)
test("callback-textedited", "love.textedited", function()
    callback("textedited", 3)
end)

test("queued-mousemoved", "Event/mousemoved", function()
    queued("mousemoved", 15, 20, -3, 1, true)
end)
test("callback-mousemoved", "love.mousemoved", function()
    callback("mousemoved", 5)
end)

test("queued-mousepressed", "Event/mousepressed", function()
    queued("mousepressed", 7, 11, 1, false, 2)
end)
test("callback-mousepressed", "love.mousepressed", function()
    callback("mousepressed", 5)
end)

test("queued-mousereleased", "Event/mousereleased", function()
    queued("mousereleased", 8, 12, 1, true, 1)
end)
test("callback-mousereleased", "love.mousereleased", function()
    callback("mousereleased", 5)
end)

test("queued-wheelmoved", "Event/wheelmoved", function()
    queued("wheelmoved", -1, 2)
end)
test("callback-wheelmoved", "love.wheelmoved", function()
    callback("wheelmoved", 2)
end)

test("queued-touchpressed", "Event/touchpressed", function()
    queued("touchpressed", object, 20, 31, 0, 0, 0.5)
end)
test("callback-touchpressed", "love.touchpressed", function()
    callback("touchpressed", 6)
end)

test("queued-touchmoved", "Event/touchmoved", function()
    queued("touchmoved", object, 21, 33, 1, 2, 0.75)
end)
test("callback-touchmoved", "love.touchmoved", function()
    callback("touchmoved", 6)
end)

test("queued-touchreleased", "Event/touchreleased", function()
    queued("touchreleased", object, 21, 33, 0, 0, 0)
end)
test("callback-touchreleased", "love.touchreleased", function()
    callback("touchreleased", 6)
end)

test("queued-joystickpressed", "Event/joystickpressed", function()
    queued("joystickpressed", object, 2)
end)
test("callback-joystickpressed", "love.joystickpressed", function()
    callback("joystickpressed", 2)
end)

test("queued-joystickreleased", "Event/joystickreleased", function()
    queued("joystickreleased", object, 3)
end)
test("callback-joystickreleased", "love.joystickreleased", function()
    callback("joystickreleased", 2)
end)

test("queued-joystickaxis", "Event/joystickaxis", function()
    queued("joystickaxis", object, 1, -0.5)
end)
test("callback-joystickaxis", "love.joystickaxis", function()
    callback("joystickaxis", 3)
end)

test("queued-joystickhat", "Event/joystickhat", function()
    queued("joystickhat", object, 2, "ld")
end)
test("callback-joystickhat", "love.joystickhat", function()
    callback("joystickhat", 3)
end)

test("queued-gamepadpressed", "Event/gamepadpressed", function()
    queued("gamepadpressed", object, "a")
end)
test("callback-gamepadpressed", "love.gamepadpressed", function()
    callback("gamepadpressed", 2)
end)

test("queued-gamepadreleased", "Event/gamepadreleased", function()
    queued("gamepadreleased", object, "b")
end)
test("callback-gamepadreleased", "love.gamepadreleased", function()
    callback("gamepadreleased", 2)
end)

test("queued-gamepadaxis", "Event/gamepadaxis", function()
    queued("gamepadaxis", object, "leftx", -0.25)
end)
test("callback-gamepadaxis", "love.gamepadaxis", function()
    callback("gamepadaxis", 3)
end)

test("queued-joystickadded", "Event/joystickadded", function()
    queued("joystickadded", object)
end)
test("callback-joystickadded", "love.joystickadded", function()
    callback("joystickadded", 1)
end)

test("queued-joystickremoved", "Event/joystickremoved", function()
    queued("joystickremoved", object)
end)
test("callback-joystickremoved", "love.joystickremoved", function()
    callback("joystickremoved", 1)
end)

test("queued-focus", "Event/focus", function()
    queued("focus", false)
end)
test("callback-focus", "love.focus", function()
    callback("focus", 1)
end)

test("queued-mousefocus", "Event/mousefocus", function()
    queued("mousefocus", true)
end)
test("callback-mousefocus", "love.mousefocus", function()
    callback("mousefocus", 1)
end)

test("queued-visible", "Event/visible", function()
    queued("visible", false)
end)
test("callback-visible", "love.visible", function()
    callback("visible", 1)
end)

test("queued-threaderror", "Event/threaderror", function()
    queued("threaderror", object, "message")
end)
test("callback-threaderror", "love.threaderror", function()
    callback("threaderror", 2)
end)

test("queued-resize", "Event/resize", function()
    queued("resize", 387, 223)
end)
test("callback-resize", "love.resize", function()
    callback("resize", 2)
end)

-- The private Xdnd source and Chromium transfer a real binary file. Keep the
-- object past dispatch and verify its stream independently of the event queue.
test("host-dropped-file", "DroppedFile", function()
    local web = love.system.getOS() == "Web"
    local title, previous = love.window.getTitle(), love.filedropped
    local file
    love.filedropped = function(value) file = value end
    love.event.clear()
    if web then print("LOVE_FILE_DROP") else love.window.setTitle("Love drop fixture") end
    for i = 1, 250 do
        love.event.pump()
        for name, value in love.event.poll() do
            if name == "filedropped" then love.handlers.filedropped(value) end
        end
        if file then break end
        love.timer.sleep(0.02)
    end
    love.filedropped = previous
    if not web then love.window.setTitle(title) end
    love.event.clear()
    assert(file, "No host file drop received")
    assert(file:type() == "DroppedFile" and file:typeOf("DroppedFile"))
    assert(file:typeOf("File") and file:typeOf("Object") and not file:typeOf("Data"))
    local name = file:getFilename()
    if web then assert(name == "love-drop#1.bin", name)
    else assert(name:sub(1,1) == "/" and name:sub(-16) == "/love-drop#1.bin", name) end
    local expected = "hello" .. string.char(0,255) .. "drop\n"
    assert(file:getMode() == "c" and file:getSize() == #expected and not file:isOpen())
    local bytes, count = file:read()
    assert(bytes == expected and count == #expected and not file:isOpen())
    assert(file:open("r") and file:read(2) == "he" and file:tell() == 2)
    assert(file:seek(5) and file:read() == expected:sub(6) and file:isEOF())
    assert(file:close() and not file:close())
    assert(file:open("r") and file:read() == expected)
    assert(file:release() and not file:release())
    assert(not pcall(function() return file:read() end))
end)

test("queued-filedropped", "Event/filedropped", function()
    queued("filedropped", object)
end)
test("callback-filedropped", "love.filedropped", function()
    callback("filedropped", 1)
end)

test("queued-directorydropped", "Event/directorydropped", function()
    queued("directorydropped", "folder name")
end)
test("callback-directorydropped", "love.directorydropped", function()
    callback("directorydropped", 1)
end)

test("queued-lowmemory", "Event/lowmemory", function()
    queued("lowmemory")
end)
