--!view
local react = require("ziran/react")
local app = require("./main.tsx")
local content = app.Screen()

return react.createElement("window", table.torecord({ title = "HTML controls", w = 820, h = 1000, bg = "#f2f5f7" }), content)
