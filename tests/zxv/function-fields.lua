local errors = require("ziran/python/exceptions.c").types
assert(errors.ValueError.__name__ == "ValueError")
assert(errors.ValueError.__base__.__name__ == "Exception")
for _, key in ipairs({"name", "length", "prototype"}) do
  assert(not pcall(function() return errors.ValueError[key] end))
end
local plain = function() return 7 end
for _, key in ipairs({"missing", "call", "bind", "constructor", "name"}) do
  assert(not pcall(function() return plain[key] end))
end
local old = debug.getmetatable(plain)
debug.setmetatable(plain, {__index = function(_, key) return key end})
assert(plain.custom == "custom")
assert(errors.ValueError.__name__ == "ValueError")
debug.setmetatable(plain, old)
print("PASS Lua portable constructor fields and function metatables")
