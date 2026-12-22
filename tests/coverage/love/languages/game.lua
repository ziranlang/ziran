local frames = 0
function love.keypressed(key, _, isrepeat)
  print("key", key, isrepeat)
end
function love.update(dt)
  frames = frames + 1
  if frames == 2 then
    love.window.setTitle("Game")
    print("title", love.window.getTitle())
    love.filesystem.setIdentity("ziran-love-languages")
    love.filesystem.write("note.txt", "saved")
    print("file", (love.filesystem.read("note.txt")))
    love.math.setRandomSeed(7)
    local roll = love.math.random(6)
    print("random", roll >= 1 and roll <= 6)
    love.event.push("keypressed", "b", "b", false)
  end
  if frames == 5 then
    love.event.quit()
  end
end
function love.draw()
  if frames ~= 2 then
    return
  end
  local canvas = love.graphics.newCanvas(32, 32)
  love.graphics.setCanvas(canvas)
  love.graphics.setColor(1, 0, 0)
  love.graphics.polygon("fill", { 0, 0, 32, 0, 32, 32, 0, 32 })
  love.graphics.setColor(0, 0, 1)
  love.graphics.ellipse("fill", 16, 16, 8, 8)
  love.graphics.setCanvas()
  local pixels = canvas:newImageData()
  local r, _, b = pixels:getPixel(2, 2)
  print("corner", r, b)
  r, _, b = pixels:getPixel(16, 16)
  print("middle", r, b)
end
