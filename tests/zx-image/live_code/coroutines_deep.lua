-- Coroutines in coroutines, errors after a wait, and collections while they wait.
local log = {}
local function producer(...)
  local n = select("#", ...)
  for i = 1, 40 do
    local t = {}
    for k = 1, 50 do t[k] = {i, k, tostring(i * k)} end
    coroutine.yield(t[7][3], n, ...)
    if i % 10 == 0 then collectgarbage() end
  end
  error({code = 7})
end
local function run(name)
  local inner = coroutine.create(producer)
  local out = coroutine.wrap(function(...)
    local first = ...
    while true do
      local ok, a, b, c = coroutine.resume(inner, ...)
      if not ok then
        local good, e = pcall(function() coroutine.yield("mid"); error(a, 0) end)
        coroutine.yield("error", good, e.code, coroutine.status(inner), first)
        return "over"
      end
      coroutine.yield(a, b, c)
    end
  end)
  local last
  for i = 1, 43 do
    last = {out(name, "x", nil)}
    log[#log + 1] = tostring(last[1]) .. ":" .. tostring(last[2]) .. ":" .. tostring(last[3])
  end
  return last[1]
end
for i = 1, 3 do print(run("n" .. i)) end
print(#log, log[1], log[40], log[41], log[42], log[43])

local function deep(n)
  if n == 0 then coroutine.yield("bottom") return 0 end
  return 1 + deep(n - 1)
end
local c = coroutine.create(function() return deep(150) end)
print(coroutine.resume(c))
collectgarbage()
print(coroutine.resume(c))

local meta = setmetatable({}, {
  __index = function(_, key) return coroutine.yield(key) end,
  __add = function(a, b) return coroutine.yield("add") end,
  __call = function(_, x) return coroutine.yield("call", x) end,
})
local m = coroutine.wrap(function() return meta.name, meta + 1, meta(5) end)
print(m(), m(1), m(2), m(3))
local s = coroutine.wrap(function()
  local t = {3, 1, 2}
  local ok, e = xpcall(function() coroutine.yield("in") error("x", 0) end, function(e) return "handled " .. e end)
  for k, v in (function() return coroutine.yield("iterator") end) do return ok, e, k, v end
end)
print(s(), s(), s("k", "v"))
for i = 1, 200 do
  local w = coroutine.wrap(function(x) coroutine.yield(x) end)
  w(i)
end
collectgarbage()
print(collectgarbage("count") < 20000)
