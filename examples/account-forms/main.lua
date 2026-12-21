--!view
local react = require("ziran/react")
local app = require("./main.tsx")
local content = app.Screen()

return react.createElement("window", table.torecord({ title = "Account forms cookbook", w = 1000, h = 820, bg = "#edf1f4" }), content)
