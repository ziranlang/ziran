--!view
local react = require("../../modules/react")
local app = require("./main.tsx")
local content = app.Screen()

return react.createElement("window", table.torecord({ title = "Three", w = 720, h = 420, bg = "#101010" }), content)
