-- A game owns its window and forwards events to an offset Ziran view.
local ui = require("ziran/love/ui")
local entered = ""
local function field(id)
  return table.torecord({
    tag = "input",
    props = table.torecord({
      id = id,
      style = "width:180px;height:40px",
      onInput = function(value) entered = value end
    }),
    children = table.array()
  })
end

local function tap(cancelled)
  assert(ui.mousepressed(50, 50, 1, true))
  assert(ui.mousereleased(50, 50, 1, true, cancelled and 0 or 1))
end

local function check(id, letter)
  entered = ""
  ui.open(field(id))
  assert(ui.isOpen())
  ui.draw(30, 30, 320, 220)
  assert(not ui.mousepressed(10, 10, 1))
  tap(true)
  ui.textinput("x")
  assert(entered == "", "cancelled touch focused the field")
  tap(false)
  ui.draw(30, 30, 320, 220)
  ui.textinput(letter)
  assert(entered == letter, "unexpected input: " .. entered)
  ui.draw(30, 30, 520, 300)
  ui.textinput("b")
  assert(entered == letter .. "b", "resize lost focus: " .. entered)
  ui.close()
  assert(not ui.isOpen())
end

function love.draw()
  check("named", "a")
  check(nil, "c")
  print("PASS love.ui lifecycle")
  love.event.quit()
end
