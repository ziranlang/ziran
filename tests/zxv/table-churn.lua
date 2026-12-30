-- Tables whose keys come and go: contents, traversal, length and memory.
local seed = 7
local function random(n)
  seed = (seed * 16807) % 2147483647
  return seed % n + 1
end
local function count(t)
  local n = 0
  for _ in pairs(t) do n = n + 1 end
  return n
end

-- Random inserts, replacements and deletes of every kind of key.
local t, mirror, keys = {}, {}, {}
for i = 1, 400 do
  local kind = i % 5
  keys[i] = kind == 0 and {} or kind == 1 and "k" .. i or kind == 2 and i + 0.5
    or kind == 3 and i or function() return i end
end
for step = 1, 60000 do
  local i = random(400)
  if random(2) == 1 then
    t[keys[i]], mirror[i] = step, step
  else
    t[keys[i]], mirror[i] = nil, false
  end
end
local live = 0
for i = 1, 400 do
  assert(t[keys[i]] == (mirror[i] or nil))
  if mirror[i] then live = live + 1 end
end
assert(count(t) == live)

-- Deleting and replacing during a traversal visits every key exactly once.
for _, step in ipairs{1, 2, 3} do
  local subject, seen, visits = {}, {}, 0
  for i = 1, 300 do subject[i % 2 == 0 and i / 2 or "s" .. i] = i end
  subject.gone = 1
  subject.gone = nil
  for key, value in pairs(subject) do
    assert(not seen[value])
    seen[value] = true
    visits = visits + 1
    if step == 1 or step == 3 and value % 2 == 0 then
      subject[key] = nil
    else
      subject[key] = -value
    end
  end
  assert(visits == 300)
  assert(count(subject) == (step == 1 and 0 or step == 2 and 300 or 150))
  local key = next(subject)
  while key ~= nil do
    subject[key] = nil
    key = next(subject, key)
  end
  assert(next(subject) == nil)
end

-- An array part beside a hash part that churns.
local mixed = {}
for i = 1, 50 do mixed[i] = i end
for i = 1, 5000 do
  mixed["x" .. i] = i
  mixed["x" .. i] = nil
  if i % 500 == 0 then assert(#mixed == 50 and mixed[50] == 50) end
end
mixed[51] = 51
assert(#mixed == 51)
mixed[51] = nil
assert(#mixed == 50 and count(mixed) == 50)
local sparse = {}
for i = 200, 1, -1 do sparse[i] = i end
assert(#sparse == 200 and count(sparse) == 200)

-- Keys that share a hash slot: their distance is a power of two.
local collide = {}
for i = 1, 64 do collide[i * 65536] = i end
for i = 1, 64, 2 do collide[i * 65536] = nil end
for i = 65, 96 do collide[i * 65536] = i end
for i = 1, 96 do
  assert(collide[i * 65536] == ((i > 64 or i % 2 == 0) and i or nil))
end

-- Many deletes without any growth, then the same keys again.
local many = {}
for i = 1, 5000 do many["m" .. i] = i end
for i = 1, 5000 do many["m" .. i] = nil end
assert(next(many) == nil and many.m1 == nil)
for i = 1, 5000 do many["m" .. i] = -i end
assert(count(many) == 5000 and many.m5000 == -5000)

-- Emptying and refilling one table, and a set of short-lived objects. The
-- objects must be released, and neither may take time that grows with its past.
local function kilobytes()
  collectgarbage() collectgarbage()
  return collectgarbage("count")
end
local refill = {}
local before = kilobytes()
for _ = 1, 100 do
  for i = 1, 200 do refill[{}] = i end
  for key in pairs(refill) do refill[key] = nil end
end
local set = {}
for _ = 1, 50000 do
  local object = {}
  set[object] = true
  set[object] = nil
end
assert(kilobytes() - before < 400)

-- Clearing a missing key must not disturb a traversal, however full the table.
-- Lua 5.1 itself can stop here with "invalid key to 'next'".
for size = 1, 40 do
  local full = {}
  for i = 1, size do full["f" .. i] = i end
  local visits = 0
  for key in pairs(full) do
    full[key] = nil
    full["missing" .. visits] = nil
    visits = visits + 1
  end
  assert(visits == size and next(full) == nil and #full == 0)
  full.f1 = 1
  assert(full.f1 == 1 and next(full) == "f1" and next(full, "f1") == nil)
end

-- A queue, and a table that stays half full while its keys are replaced.
local queue, head = {}, 1
for tail = 1, 200000 do
  queue[tail] = tail
  if tail > 10 then
    assert(queue[head] == head)
    queue[head] = nil
    head = head + 1
  end
end
assert(count(queue) == 10)
local half = {}
for i = 1, 50000 do
  half["h" .. i] = i
  if i > 512 then half["h" .. i - 512] = nil end
end
assert(count(half) == 512 and half.h50000 == 50000 and half.h49488 == nil)

-- A table that was large becomes small again once new keys come in.
local large = {}
for i = 1, 20000 do large["l" .. i] = true end
local full = kilobytes()
for i = 1, 20000 do large["l" .. i] = nil end
for i = 1, 40000 do large["n" .. i] = true large["n" .. i] = nil end
assert(kilobytes() < full / 2 + before)
print("PASS Lua tables with keys that come and go")
