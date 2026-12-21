--!view
local react = require("ziran/react")
local app = require("./main.tsx")
local content = app.Counter()

return react.createElement("window", table.torecord({ title = "css", w = 260, h = 180, bg = "#101010" }), content)
