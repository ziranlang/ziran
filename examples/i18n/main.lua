--!view
local react = require("../../modules/react")
local i18n = require("../../modules/i18n/i18n.ts")
local translate = i18n.createI18n(table.array(
  "greeting|Hello\nnext|Change language\n",
  "greeting|Hallo\nnext|Sprache wechseln\n",
  "greeting|Hola\nnext|Cambiar idioma\n"))

local function content()
  local language = react.useState(0)
  local function advance() language[2]((language[1] + 1) % 3) end
  local text = react.createElement("p", table.torecord({}), translate(language[1], "greeting"))
  local button = react.createElement("button", table.torecord({ onClick = advance }), translate(language[1], "next"))
  return react.createElement("div", table.torecord({ padding = 20, gap = 12 }), table.array(text, button))
end

return react.createElement("window", table.torecord({ title = "Translation example", w = 320, h = 160 }), react.createRoot(content))
