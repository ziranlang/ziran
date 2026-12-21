--!view
local react = require("ziran/react")
local app = require("./main.tsx")
local content = react.createRoot(app.App)

return react.createElement("window", table.torecord({ title = "Folder", w = 480, h = 440 }), content)
