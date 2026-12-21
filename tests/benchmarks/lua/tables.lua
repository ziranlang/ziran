-- Each read selects the next address. A loop-invariant field load would only
-- measure how well a compiler hoists the load out of the loop.
local size = 251
local links, nodes, mixed, ground, writes = {}, {}, {}, {}, {}
for i = 1, size do
  links[i] = (i + 72) % size + 1
  ground[i - 1] = links[i] - 1
  writes[i] = 0
  nodes[i] = {id = i}
  mixed[i] = {id = i}
  if i % 2 == 0 then mixed[i].extra = i end
end
for i = 1, size do
  nodes[i].next = nodes[links[i]]
  mixed[i].next = mixed[links[i]]
end

local function dense(t, count)
  local k = 1
  for i = 1, count do k = t[k] end
  return k
end

local function field(node, count)
  for i = 1, count do node = node.next end
  return node.id
end

-- Shovey uses a zero-based board and reads game.ground[source].
local function nested(game, count)
  local k = 0
  for i = 1, count do k = game.ground[k] end
  return k + 1
end

local function update(t, count)
  local k = 1
  for i = 1, count do
    k = links[k]
    t[k] = i
  end
  return k
end

-- Both layouts must observe mutation, a deleted key and then a resize.
-- A cached offset must never keep a value or bypass the receiver's __index.
local a = {id = 1, next = false}
local misses = 0
local b = setmetatable({id = 2, extra = true, next = 0}, {
  __index = function(_, key)
    misses = misses + 1
    if key == 'next' then return 17 end
  end
})
local function read(t) return t.next end
assert(read(a) == false and read(b) == 0 and read(a) == false and misses == 0)
b.next = nil
assert(read(b) == 17 and misses == 1)
for i = 1, 40 do b['other' .. i] = i end
b.next = 42
assert(read(b) == 42 and read(a) == false and misses == 1)

local hole = setmetatable({11, 22, 33}, {
  __index = function(_, key)
    misses = misses + 1
    return key + 100
  end
})
local function index(t, k) return t[k] end
assert(index(hole, 2) == 22)
hole[2] = nil
assert(index(hole, 2) == 102 and misses == 2)
hole[2] = false
assert(index(hole, 2) == false and misses == 2)
assert(index(hole, 0) == 100 and index(hole, 1.5) == 101.5 and misses == 4)

-- False is present. Deleting it is an ordinary write, but inserting into the
-- resulting hole must invoke __newindex exactly once, even within capacity.
local stores = 0
local guarded = setmetatable({11, false, 33}, {
  __newindex = function(t, key, value)
    stores = stores + 1
    rawset(t, key, value + 10)
  end
})
local function put(t, key, value) t[key] = value end
put(guarded, 2, 8)
assert(guarded[2] == 8 and stores == 0)
put(guarded, 2, nil)
assert(guarded[2] == nil and stores == 0)
put(guarded, 2, 7)
assert(guarded[2] == 17 and stores == 1)
put(guarded, 2, false)
assert(guarded[2] == false and stores == 1)

local count = tonumber(os.getenv('ZX_TABLE_STEPS'))
local clock = os.clock
local function measure(label, fn, input)
  fn(input, 10007)
  local start = clock()
  local result = fn(input, count)
  local elapsed = clock() - start
  local sum = 0
  if label == 'update' then
    for i = 1, size do sum = sum + input[i] end
  end
  print(string.format('%s %d %d %.9f', label, result, sum, elapsed))
end

measure('dense', dense, links)
measure('field', field, nodes[1])
measure('mixed', field, mixed[1])
measure('nested', nested, {ground = ground})
measure('update', update, writes)
