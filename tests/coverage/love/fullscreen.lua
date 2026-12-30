local previous = false
function love.load()
  assert(love.window.setMode(320, 200))
  print("ready")
end
function love.keypressed(key)
  if key == "f" then
    print("toggle")
    assert(love.window.setFullscreen(not love.window.getFullscreen(), "desktop"))
  end
end
function love.update()
  local active = love.window.getFullscreen()
  if active ~= previous then
    previous = active
    print(active and "entered" or "left")
  end
end
