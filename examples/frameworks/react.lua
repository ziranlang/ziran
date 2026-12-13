--!view
local react = require("../../modules/react")
local function element(tag, props, ...)
  return react.createElement(tag, table.torecord(props), table.array(...))
end

local function vote(name, color, state)
  return element("button", {
    style = "padding:12px;margin:4px;background:" .. color .. ";color:white;border:0;border-radius:9px;font:inherit",
    onClick = function() state[2](state[1] + 1) end
  }, name .. " · " .. state[1])
end

local function poll()
  local tea = react.useState(0)
  local coffee = react.useState(0)
  local total = tea[1] + coffee[1]
  local percent = total > 0 and math.floor(100 * tea[1] / total + 0.5) or 50
  return element("section", {
    style = "padding:32px 18px;text-align:center;background:#fff;color:#142f29;font:18px system-ui"
  },
    element("h2", {}, "Tea or coffee?"),
    element("div", {
      style = "display:flex;height:14px;border-radius:7px;overflow:hidden;background:#c66a37;margin:24px auto;max-width:360px"
    }, element("div", { style = "background:#148268;width:" .. percent .. "%" })),
    vote("Tea", "#106b55", tea),
    vote("Coffee", "#974219", coffee)
  )
end

return element("window", { title = "Morning poll", w = 520, h = 260 }, react.createRoot(poll))
