--!view
local react = require("ziran/react")
local app = require("./main.tsx")
local content = react.createRoot(app.Shell)

return react.createElement("window", table.torecord({ title = "Shell", w = 760, h = 480 }), content)
