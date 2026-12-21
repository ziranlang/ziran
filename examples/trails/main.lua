--!view
local react = require("ziran/react")
local app = require("./main.tsx")
local content = react.createRoot(app.Guide)

return react.createElement("window", table.torecord({ title = "Field guide", w = 393, h = 745 }), content)
