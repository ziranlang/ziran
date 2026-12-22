--!view
local react = require("ziran/react")
local function element(tag, props, ...)
  return react.createElement(tag, table.torecord(props), table.array(...))
end

local function counter()
  local count = react.useState(0)
  return element("div", { padding = 16, color = "#fff" },
    element("p", { ["font-size"] = 16 }, "count: " .. count[1]),
    element("button", { onClick = function() count[2](count[1] + 1) end }, "+1"))
end

return element("window", { title = "counter", w = 220, h = 140, bg = "#101010" },
  react.createRoot(counter))
