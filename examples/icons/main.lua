--!view
local react = require("ziran/react")
local app = require("./icons.tsx")
local content = app.Screen()

return react.createElement("window", table.torecord({ title = "Ziran icons", w = 640, h = 720 }), content)
