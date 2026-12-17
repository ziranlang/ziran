local range = require("math.range")

local samples = { 10, 20, 30, 40, 50, 60 }
local r = range.plan(#samples, -2)
for i = 0, r.count - 1 do
  print(samples[r.first + i * r.step + 1])
end
