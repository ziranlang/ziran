--!view
local react = require("ziran/react")
local function element(tag, props, ...)
  return react.createElement(tag, table.torecord(props), table.array(...))
end

local function cell(text)
  return element("td", { bg = "#222", color = "#fff" }, text)
end

return element("window", { title = "elements", w = 360, h = 360, bg = "#1a1a1a" },
  element("div", { padding = 16, color = "#fff" },
    element("h1", { color = "#fff" }, "Elements"),
    element("p", { color = "#ccc" }, "A ", element("strong", {}, "paragraph"),
      " with ", element("em", {}, "inline"), " text and ", element("a", { color = "#6cf" }, "a link"), "."),
    element("hr", {}),
    element("ul", {}, element("li", { color = "#ddd" }, "one"), element("li", { color = "#ddd" }, "two")),
    element("table", {}, element("tr", {}, cell("A"), cell("B")), element("tr", {}, cell("C"), cell("D"))),
    element("input", { value = "placeholder" }),
    element("img", { width = 120, height = 60 })))
