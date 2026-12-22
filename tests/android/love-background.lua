-- The game of love-background.py: reports what a waiting game must not do.
local frames, longest, music, tone = 0, 0
local since = love.timer.getTime()

local function log(...)
  io.stderr:write("BG ", table.concat({ ... }, " "), "\n")
end

local function sound()
  return "music " .. tostring(music:isPlaying()) .. " tone " .. tostring(tone:isPlaying())
end

function love.load()
  local rate = 22050
  local data = love.sound.newSoundData(rate, rate, 16, 1)
  for i = 0, rate - 1 do data:setSample(i, 0.05 * math.sin(i * 440 * 2 * math.pi / rate)) end
  music, tone = love.audio.newSource(data), love.audio.newSource(data)
  for _, source in ipairs({ music, tone }) do
    source:setLooping(true)
    source:play()
  end
  tone:pause()
end

function love.focus(value) log("focus", tostring(value)) end
function love.visible(value) log("visible", tostring(value), sound()) end
function love.urlopened(url) log("url", url, sound()) end

function love.update(dt)
  frames, longest = frames + 1, math.max(longest, dt)
  local now = love.timer.getTime()
  if now - since >= 1 then
    log("frames", tostring(frames), "longest", ("%.3f"):format(longest), sound())
    frames, longest, since = 0, 0, now
  end
end

function love.draw()
  love.graphics.clear(0.1, 0.3, 0.2)
end
