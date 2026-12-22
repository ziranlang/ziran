-- Arithmetic and comparisons in loops whose values change kind on the way.
local function show(...)
  local out = {}
  for i = 1, select("#", ...) do out[i] = tostring((select(i, ...))) end
  print(table.concat(out, " "))
end
local nan, inf = 0 / 0, 1 / 0
for _, step in ipairs { { 1, 9, 2 }, { 9, 1, -2 }, { 0, 1, 0.25 }, { 1, 3, inf }, { 3, 1, -inf }, { 1, 2, nan }, { nan, 2, 1 }, { 1, nan, 1 } } do
  local n, sum = 0, 0
  for k = step[1], step[2], step[3] do n = n + 1; sum = sum + k; if n > 20 then break end end
  show("steps", n, sum == sum and sum or "nan")
end
local function count(f) local n = 0; f(function(k) n = n + 1; return n > 50 end); return n end
show("literal", count(function(add) for k = 100, 1, -3 do if add(k) then break end end end),
  count(function(add) for k = 1, 10, 0.5 do if add(k) then break end end end),
  count(function(add) for k = 5, 1 do if add(k) then break end end end),
  count(function(add) for k = 1, 5, -1 do if add(k) then break end end end),
  count(function(add) for k = 1, 3, 0 do if add(k) then break end end end),
  count(function(add) for k = 3, 1, -0.0 do if add(k) then break end end end))
local seen = 0
local meta = {
  __add = function(a, b) seen = seen + 1; return 1000 end,
  __lt = function() seen = seen + 1; return true end,
  __eq = function() seen = seen + 1; return true end,
}
local function mixed(at, value)
  local s, below, same = 0, 0, 0
  local limit = 500
  for k = 1, 3000 do
    if k == at then s = value end
    s = s + k
    if s < limit then below = below + 1 end
    if s == limit then same = same + 1 end
    if s ~= s then same = same + 2 end
    if k == at + 5 then s = 0 end
  end
  return s, below, same
end
show("number", mixed(1500, 7))
show("string", mixed(1500, "7"))
show("nan", mixed(1500, nan))
show("infinity", mixed(1500, -inf))
show("table", mixed(1500, setmetatable({}, meta)))
show("seen", seen)
for _, bad in ipairs { "x", true, {}, print } do
  local ok, message = pcall(mixed, 1500, bad)
  show(ok, message)
end
show(pcall(function() local s; for k = 1, 2000 do if k == 1999 then s = nil else s = k end; s = s + 1 end end))
show(pcall(function() local t = {}; for k = 1, 2000 do if k == 1999 then k = t end; if k < 5 then t[k] = k end end end))
local function signs()
  local z, n = 0, 0
  for k = 1, 2000 do z = z * -1; if 1 / z < 0 then n = n + 1 end end
  return n
end
show("minus zero", signs())
local function compare(a, b)
  local lt, le, gt, ge, eq, ne = 0, 0, 0, 0, 0, 0
  for k = 1, 1000 do
    local x = a + 0
    if x < b then lt = lt + 1 end if x <= b then le = le + 1 end if x > b then gt = gt + 1 end
    if x >= b then ge = ge + 1 end if x == b then eq = eq + 1 end if x ~= b then ne = ne + 1 end
  end
  return lt, le, gt, ge, eq, ne
end
show(compare(1, 2)) show(compare(2, 1)) show(compare(2, 2)) show(compare(nan, 1)) show(compare(1, nan)) show(compare(-0.0, 0)) show(compare(inf, inf))
local function nested()
  local s = 0
  for i = 1, 40 do
    for k = 1, 60 do
      local v = i * k - 3 / k
      if v > 100 then s = s + v else s = s - 1 end
    end
    if s > 1e6 then s = -s end
  end
  return string.format("%.17g", s)
end
show("nested", nested())
local shared = 0
local add = function(k) shared = shared + k end
for k = 1, 2000 do add(k); if shared > 1e5 then shared = 0 end end
show("captured", shared)
local late = coroutine.wrap(function() local s = 0; for k = 1, 300 do s = s + k; if k % 100 == 0 then coroutine.yield(s) end end end)
show("yield", late(), late(), late())
