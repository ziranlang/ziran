--!view
local react = require("ziran/react")
local app = require("./main.tsx")
local content = app.Screen()

return react.createElement("window", table.torecord({ title = "Petal Catch", w = 400, h = 600, bg = "#102c29", onCloseRequest = app.closeGame }), content)
