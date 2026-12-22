--!view
local react = require("../../modules/react")
local function element(tag, props, ...)
  return react.createElement(tag, table.torecord(props), table.array(...))
end

local function counter(start)
  local count = react.useState(start)
  return element("div", { padding = 16 },
    element("p", {}, "Count: " .. count[1]),
    element("button", { onClick = function() count[2](count[1] + 1) end }, "+1"))
end

local function counters()
  return element("main", { padding = 16, color = "#fff" }, element("h1", {}, "Counters"), counter(0), counter(10))
end

return element("window", { title = "Counters", w = 400, h = 240, bg = "#101010" }, react.createRoot(counters))
