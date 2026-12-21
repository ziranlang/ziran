--!view
local react = require("../../modules/react")
local app = require("./main.tsx")
local content = app.Screen()

return react.createElement("window", table.torecord({ title = "Material UI", w = 960, h = 800, bg = "#fafafa" }), content)
