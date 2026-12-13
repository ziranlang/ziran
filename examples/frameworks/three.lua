--!view
local three = require("../../modules/three/three")
local fiber = require("../../modules/three/fiber")
local scene = three.Scene()
local stack = three.Group()
local light = three.DirectionalLight("#fff6e6", 3)
light.position.set(3, 5, 4)
scene.add(stack, light, three.AmbientLight("#ffffff", 0.8))

local colors = { "#167eaa", "#1fbaad", "#ffae45", "#ff624d" }
for i = 0, 3 do
  local tile = three.Mesh(
    three.BoxGeometry(1.8, 0.32, 1.8),
    three.MeshStandardMaterial(table.torecord { color = colors[i + 1] })
  )
  tile.position.y = (i - 1.5) * 0.48
  tile.rotation.y = i * 0.36
  stack.add(tile)
end

local spinning = true
local last = 0
local function frame(now)
  if spinning and last > 0 then
    stack.rotation.y = stack.rotation.y + (now - last) / 1000
  end
  last = now
end

local canvas = fiber.Canvas(table.torecord {
  style = "height:320px;display:block",
  camera = table.torecord { position = table.array(0, 2.4, 4.5), fov = 40 },
  onClick = function() spinning = not spinning end,
  onFrame = frame,
  children = table.array(scene)
})
return table.torecord {
  tag = "window",
  props = table.torecord { title = "Twisted stack", w = 720, h = 320 },
  children = table.array(canvas)
}
