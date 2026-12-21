--!view
local react = require("ziran/react")
local gallery = require("./showcase.tsx")
local content = react.createRoot(gallery.Showcase)

return react.createElement("window", table.torecord({ title = "Material UI", w = 800, h = 840 }), content)
