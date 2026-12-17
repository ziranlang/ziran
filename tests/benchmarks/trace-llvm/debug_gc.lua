-- Debug hooks must see every interpreted event; retained code must retire safely.
local function loop(n)
  local total = 0
  for i = 1, n do total = total + (i % 7) * (i % 11) end
  return total
end
print(loop(24000))
local lines = 0
local function hook() lines = lines + 1 end
-- LuaJIT machine traces omit line events; disable this function while debugging.
-- Ziran has no jit library and exercises its ordinary hook invalidation here.
if jit then jit.off(loop, true) end
debug.sethook(hook, 'l')
local hooked = loop(2400)
debug.sethook()
if jit then jit.on(loop, true) end
print(hooked, lines > 2400)
print(loop(24000))
local keep = {value = 41}
local retained = function(x) return keep.value + x end
for cycle = 1, 12 do
  local objects = {}
  for i = 1, 3000 do objects[i] = {value = i} end
  collectgarbage('collect')
  print(retained(cycle), objects[3000].value, loop(2400))
end
collectgarbage('collect')
print(loop(24000), retained(1))
