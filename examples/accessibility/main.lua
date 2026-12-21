--!view
local react = require("ziran/react")
local app = require("./main.tsx")
local content = app.Semantic(table.torecord({ on = false }))

return react.createElement("window", table.torecord({ title = "accessibility", w = 320, h = 220, bg = "#101010" }), content)
