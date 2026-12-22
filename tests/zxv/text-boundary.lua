local bridge = require("./text-boundary.ts")
local text = "café😀"
assert(bridge.typedLength(text) == 6)
assert(bridge.typedUnit(text, 3) == 233)
assert(bridge.typedUnit(text, 4) == 55357)
assert(bridge.typedUnit(text, 5) == 56832)
assert(bridge.explicitLength(text) == 6)
assert(bridge.utf8Hex(text) == "636166c3a9f09f9880")
assert(bridge.binaryHex(text) == "636166e93d00")
local invalid = string.char(0, 255, 195, 169)
local ok, message = pcall(bridge.typedLength, invalid)
assert(not ok and message:find("argument #1 is not valid UTF-8 text", 1, true))
ok, message = pcall(bridge.typedUnit, invalid, 1)
assert(not ok and message:find("argument #1 is not valid UTF-8 text", 1, true))
assert(bridge.utf8Hex(invalid) == "00ffc3a9")
ok, message = pcall(bridge.binaryHex, invalid)
assert(not ok and tostring(message))
assert(#invalid == 4)
bridge.writeFiles(text, invalid)

local c = require("./text-boundary.c")
assert(#text == 9 and #"é" == 2)
assert(c.length(text) == 6 and c.unit(text, 3) == 233 and c.length("é") == 1)
assert(c.length("a\0é") == 3 and c.unit("a\0é", 1) == 0 and c.unit("a\0é", 2) == 233)
assert(c.length("plain") == 5 and c.length("pl" .. "ain") == 5 and c.length("") == 0)
assert(c.last(1, 2, 3, 4, 5, "é") == 1 and c.last("é") == 1)
local _, piped = pcall(c.length, "é")
assert(piped == 1 and coroutine.wrap(c.length)("é") == 1)
for _, bad in ipairs({"\255", "a\0\255", "\195", "\237\160\128", "é\192\128"}) do
  assert(c.is_bytes(bad) and c.length(bad) == #bad and c.same(bad) == bad)
  assert(c.unit(bad, #bad - 1) == bad:byte(-1))
end
assert(not c.is_bytes("\239\191\189") and c.length("\239\191\189") == 1)

local record = table.torecord({["é"] = "é😀", cut = function(s) return s:sub(1, 2) end})
assert(c.field(record, "é") == 3 and record["é"] == "é😀" and #record["é"] == 6)
assert(c.call_field(record, "cut", "éa") == 1)
record["é"] = "éé"
assert(c.field(record, "é") == 2)
local list = table.array("é", "a")
assert(c.field(list, 0) == 1)
list[1] = "éé"
assert(c.field(list, 0) == 2)

local function id(s) return s end
assert(c.call(function(s) return s .. "é" end, "é") == 2)
assert(c.call(function(s) return ("x"):rep(#s) end, "é") == 2)
assert(c.call(function(s) return id(s) end, "é") == 1)
assert(c.call(function(s) return s, "second" end, "é") == 1)
assert(c.call(string.upper, "é") == 1)
assert(c.same(id) == id and c.same(string.rep) == string.rep and c.same(c.same) == c.same)
record.id = id
assert(record.id == id)

local returned = c.text(0)
assert(#returned == 6 and returned == "é😀" and returned:byte(1) == 195)
assert(returned:sub(1, 2) == "é" and returned .. "" == "é😀" and returned < "ê")
assert(returned:find("😀", 1, true) == 3 and ("%s"):format(returned) == "é😀")
assert(({["é😀"] = 1})[returned] == 1 and rawequal(returned, "é😀"))
assert(returned:rep(2) == "é😀é😀" and table.concat({returned, "a"}) == "é😀a")
assert(c.length(returned) == 3)

local resolved = bridge.resolved()
assert(not pcall(function() resolved["then"](17) end))
local chained = resolved["then"](resolved, function(value)
  assert(value == 17)
  return value + 1
end)
local caught = bridge.rejected():catch(function(value)
  assert(value == 23)
  return value + 1
end)
local settled = 0
local function completed()
  settled = settled + 1
  if settled == 3 then
    print("PASS Lua text boundaries and direct Promise receivers")
  end
end
chained["then"](chained, function(value)
  assert(value == 18)
  completed()
end)
caught["then"](caught, function(value)
  assert(value == 24)
  completed()
end)
chained:finally(function()
  assert(settled >= 1)
  completed()
end)
