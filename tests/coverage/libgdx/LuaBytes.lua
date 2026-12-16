-- Lua byte strings and nil arguments retain their ordinary language meaning.
-- Unicode decoding belongs to the portable API's explicit text boundary.
local text = "á😀Z"
assert(#text == 7)
assert(string.byte(text, 1) == 195)
assert(string.byte(text, 3) == 240)
assert(string.sub(text, 3, 6) == "😀")
local binary = string.char(0, 255, 192, 128)
assert(#binary == 4)
assert(string.byte(binary, 1) == 0)
assert(string.byte(binary, 2) == 255)
assert(string.byte(binary, 3) == 192)
assert(string.byte(binary, 4) == 128)
local value = {}
local function observe(a, b, c)
  assert(a == value and b == nil and c == nil)
  return a
end
assert(observe(value, nil, nil) == value)
print("PASS Lua byte strings and nil identity")
