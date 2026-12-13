local angle = 0
local speed = 1

function love.load()
  love.window.setMode(720, 360)
  love.graphics.setBackgroundColor(0.05, 0.08, 0.18)
end

function love.mousepressed()
  speed = -speed
end

function love.update(dt)
  angle = angle + dt * speed
end

function love.draw()
  local g = love.graphics
  g.setColor(1, 0.75, 0.26)
  g.circle("fill", 360, 180, 32)
  for i = 1, 3 do
    local radius = 30 + i * 40
    local phase = angle * 2 / i + i * 2
    g.setColor(0.2, 0.31, 0.47)
    g.circle("line", 360, 180, radius)
    g.setColor(0.2 * i, 0.95, 1)
    g.circle("fill", 360 + radius * math.cos(phase), 180 + radius * math.sin(phase), 5 + i * 3)
  end
end
