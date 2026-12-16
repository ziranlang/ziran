local bridge = require("./text-boundary.ts")
local text = "café😀"
assert(bridge.typedLength(text) == 6)
assert(bridge.typedUnit(text, 3) == 233)
assert(bridge.typedUnit(text, 4) == 55357)
assert(bridge.typedUnit(text, 5) == 56832)
assert(bridge.explicitLength(text) == 6)
assert(bridge.utf8Hex(text) == "636166c3a9f09f9880")
assert(bridge.binaryHex(text) == "636166c3a9f09f9880")
local invalid = string.char(0, 255, 195, 169)
assert(bridge.typedLength(invalid) == 3)
assert(bridge.typedUnit(invalid, 1) == 65533)
assert(bridge.explicitLength(invalid) == 3)
assert(bridge.utf8Hex(invalid) == "00efbfbdc3a9")
assert(bridge.binaryHex(invalid) == "00ffc3a9")
assert(#invalid == 4)
bridge.writeFiles(text, invalid)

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
