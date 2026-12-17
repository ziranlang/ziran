local gltf = require("gltf.gltf")
local utf8 = require("text.utf8")

local json = '{"asset":{"version":"2.0"},"nodes":[{"name":"Root"}]}'
local model = gltf.inspect(utf8.encodeUtf8(json))
if model.ok then
  print(model.nodes)
else
  print(model.error)
end
