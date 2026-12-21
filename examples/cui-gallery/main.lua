--!view
local react = require("ziran/react")
local gallery = require("./examples.tsx")
local content = gallery.Sampler(function() return false end)

return react.createElement("window", table.torecord({ title = "Sampling console", w = 640, h = 480 }), content)
