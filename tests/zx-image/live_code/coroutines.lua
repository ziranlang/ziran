-- Coroutines that switch inside loops and nested calls, and protected errors.
local function walk(list, depth)
  for i = 1, #list do
    if type(list[i]) == "table" then
      walk(list[i], depth + 1)
    else
      coroutine.yield(list[i], depth)
    end
  end
end

local sum, deepest = 0, 0
for round = 1, 20 do
  for value, depth in coroutine.wrap(function() walk({ 1, { 2, { 3, 4 } }, 5 }, 1) end) do
    sum = sum + value * round
    deepest = math.max(deepest, depth)
  end
end
print(sum, deepest)

local threads = {}
for i = 1, 10 do
  threads[i] = coroutine.create(function(start)
    local total = start
    for _ = 1, 10 do total = total + coroutine.yield(total) end
    return "end " .. total
  end)
end
local last
for round = 1, 11 do
  for i = 1, #threads do
    local ok, value = coroutine.resume(threads[i], i + round)
    last = ok and value
  end
end
print(last, coroutine.status(threads[1]))

local good, count = 0, 0
for i = 1, 200 do
  if pcall(function() if i % 2 == 0 then error("x") end count = count + 1 end) then good = good + 1 end
end
print(good, count)
local ok, message = pcall(function()
  local function endless(n) return endless(n + 1) + 1 end
  return endless(0)
end)
print(ok, #tostring(message) > 0)
local t = {}
for i = 1, 20000 do t[i % 100 + 1] = { i, tostring(i) } end
print(#t, t[1][2])
print(pcall(function() local x = nil for i = 1, 100 do if i == 90 then return x.y end end end))
