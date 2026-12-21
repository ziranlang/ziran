--!view
local react = require("ziran/react")
local function element(tag, props, ...)
  return react.createElement(tag, table.torecord(props), table.array(...))
end

return element("window", { title = "hello", w = 320, h = 200, bg = "#101010" },
  element("div", { padding = 20 }, element("h1", { color = "#fff" }, "hello world")))
