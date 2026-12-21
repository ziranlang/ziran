--!view
local react = require("ziran/react")
local app = require("./main.tsx")
local content = react.createElement("main", table.torecord({ className = "mui brew" }), react.createRoot(app.App))

return react.createElement("window", table.torecord({ title = "Coffee or tea?", w = 420, h = 570 }), content)
