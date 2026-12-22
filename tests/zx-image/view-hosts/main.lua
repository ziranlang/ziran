--!view
-- Asks the view hosts while the program starts and again from an event.
local ziran = require("./hosts.ts")
local react = require("ziran/react")

local function size()
  local area = ziran.viewport()
  return '{"width":' .. area.width .. ',"height":' .. area.height .. "}"
end

local function box(id)
  local found = ziran.bounds(id)
  return found and '{"x":' .. found.x .. ',"y":' .. found.y .. ',"width":' .. found.width
    .. ',"height":' .. found.height .. "}" or "null"
end

local function attempt(call)
  local _, reason = pcall(call)
  return '"' .. tostring(reason) .. '"'
end

print("start [" .. size() .. "," .. attempt(function() ziran.bounds("field") end) .. ","
  .. attempt(function() ziran.focus("field", 2) end) .. "]")

local function ask()
  ziran.focus("field", 2)
  print("asked [" .. size() .. "," .. box("field") .. "," .. box("none") .. "]")
end

local function element(tag, props, ...)
  return react.createElement(tag, table.torecord(props), table.array(...))
end

return element("window", { title = "hosts", w = 393, h = 745 },
  element("div", { padding = 16 },
    element("button", { onClick = ask }, "ask"),
    element("div", { height = 100 }),
    element("input", { id = "field", ["aria-label"] = "field", defaultValue = "hello" }),
    element("div", { height = 2000 })))
