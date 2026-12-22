-- Collections, built-in types and classes of other languages in Lua.
local ts = require("./foreign-lists.ts")
local py = ts.python -- Lua names no Python file itself, so they arrive through TypeScript.
local c = require("./foreign-lists.c")

local function walk(step, collection)
  local out = {}
  for key, value in step(collection) do
    out[#out + 1] = tostring(key) .. "=" .. tostring(value)
  end
  return table.concat(out, " ")
end


local function check(expected, actual)
  if expected ~= actual then
    error("expected " .. tostring(expected) .. ", got " .. tostring(actual), 2)
  end
end

local function fails(expected, action, ...)
  local ok, message = pcall(action, ...)
  check(false, ok)
  if not tostring(message):find(expected, 1, true) then
    error("expected " .. expected .. ", got " .. tostring(message), 2)
  end
end

for language, module in pairs({typescript = ts, python = py, c = c}) do
  local list = module.numbers()
  check("1=30 2=10 3=20", walk(ipairs, list))
  check("1=30 2=10 3=20", walk(pairs, list))
  check(1, (next(list)))
  check(3, (next(list, 2)))
  check(nil, (next(list, 3)))
  check(20, select(3, unpack(list)))
  check(2, select("#", unpack(list, 2, 3)))
  check("30-10-20", table.concat(list, "-"))
  check("10-20", table.concat(list, "-", 2))
  check(3, table.getn(list))
  check(3, table.maxn(list))
  check(10, rawget(list, 2))

  -- Changes reach the list itself, which the other languages then see.
  table.insert(list, 40)
  table.insert(list, 1, 5)
  check("5,30,10,20,40:5", ts.shown(list))
  check("5,30,10,20,40:5", py.shown(list))
  check(30, table.remove(list, 2))
  check(40, table.remove(list))
  check("5,10,20:3", ts.shown(list))
  check(nil, table.remove(list, 9))
  table.sort(list, function(a, b) return a > b end)
  check("20,10,5:3", ts.shown(list))
  table.sort(list)
  check("5,10,20:3", ts.shown(list))
  check(list, rawset(list, 1, 6))
  check("6,10,20:3", ts.shown(list))
  fails("comparison", table.sort, list, function() error("comparison") end)
  check("6,10,20:3", ts.shown(list))
  fails("position out of bounds", table.insert, list, 9, 1)
  fails("invalid key to 'next'", next, list, "name")

  local record = module.record()
  if language == "python" then
    -- A dict is a Map, which Lua does not read as a table.
    fails("table expected, got a foreign Map", pairs, record)
  else
    if language == "c" then
      check("zebra=1 apple=2 mid=3", walk(pairs, record))
    end
    check("", walk(ipairs, record))
    check(1, rawget(record, "zebra"))
    fails("table expected, got a foreign record", table.insert, record, 1)
  end
  fails("table expected, got a foreign list", setmetatable, list, {})
end

-- The order of Object.keys: names that are indexes first.
check("2=4 10=3 zebra=1 apple=2 mid=5", walk(pairs, ts.record()))
check("apple", (next(ts.record(), "zebra")))
check(nil, (next(ts.record(), "mid")))
check(3, (ts.point():sum()))
for key, value in pairs(ts.point()) do
  check(true, key == "sum" or (key == "x" and value == 1) or (key == "y" and value == 2))
end

local seen = {}
table.foreach(ts.record(), function(key) seen[#seen + 1] = key end)
check("2 10 zebra apple mid", table.concat(seen, " "))
check("second", table.foreachi(ts.numbers(), function(i) return i == 2 and "second" or nil end))

-- A field may go away while pairs walks the record.
local fields = ts.record()
local left = {}
for key in pairs(fields) do
  left[#left + 1] = key
  fields[key] = nil
end
check(5, #left)

local names = ts.names()
check("1=b 2=ä 3=c", walk(ipairs, names))
table.insert(names, "ö")
check("b,ä,c,ö:4", ts.shown(names))
table.sort(names)
check("b,c,ä,ö:4", ts.shown(names))

-- Number views have a fixed length: items change, the length does not.
local bytes = ts.bytes()
check("1=9 2=7 3=8", walk(ipairs, bytes))
check("1=9 2=7 3=8", walk(pairs, bytes))
table.sort(bytes)
check("7 8 9", table.concat(bytes, " "))
check("0.5 1.5", (function(view) table.sort(view) return table.concat(view, " ") end)(ts.halves()))
fails("table expected, got a foreign TypedArray", table.insert, bytes, 1)
fails("table expected, got a foreign Map", pairs, ts.map())
fails("table expected, got string", pairs, "text")
fails("table expected, got nil", ipairs, nil)

check("1 and 2", (("$zebra and $apple"):gsub("%$(%w+)", ts.record())))
check(os.time({year = 2001, month = 2, day = 3, hour = 12}), os.time(ts.calendar()))

-- Functions of built-in types and classes, inherited ones and getters too.
check(false, ts.type("Array").isArray(3))
check(true, ts.type("Object").is(1, 1))
check(true, ts.type("Number").isInteger(3))
check("function", type(ts.type("Proxy").revocable))
check(true, ts.type("Date").now() > 0)
local square = ts.type("Square")
check("made", square.make())
check(4, square.sides)
check("shape", square.label)
check(nil, square.missing)
fails("attempt to index", function() return square.name end)
fails("attempt to index", function() return print.missing end)

-- The other direction: a Lua table looped over in TypeScript and Python.
check(60, ts.total({10, 20, 30}))
check("10,20,30:3", py.shown(table.array(10, 20, 30)))

print("foreign lists: ok")
