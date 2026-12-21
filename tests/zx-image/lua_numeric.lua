local function numeric_kernel()
  local result = 0
  for i = 1 + 0, 5 * 1 do
    result = ((i * 3 + 4) / 2 - i) + (-i)
  end
  return result
end

local function dynamic_kernel()
  local result = 0
  for i = 1 + 0, 5 * 1 do
    local x = i
    result = ((x * 3 + 4) / 2 - x) + (-x)
  end
  return result
end

print("numeric", numeric_kernel())
print("dynamic", dynamic_kernel())
local function touch() return 0 end
local function effectful_kernel()
  local result = 0
  for i = 1, 2 do
    result = i * 3
    touch()
  end
  return result
end
print("effectful", effectful_kernel())
for i = 1, 3 do
  for j = i + 1, i + 2 do
    print("nested", i * j - (-j))
  end
end

local function show(x)
  if x ~= x then return "nan" end
  if x == 0 then return 1 / x < 0 and "-0" or "0" end
  return tostring(x)
end
print("special", show(-0), show(-(-0)), show(0 / 0), show(1 / -0),
      show(-0 * 2), show(-0 + -0), show(0 - -0), show((1e16 + 1) - 1e16))
local x = 2
x = "6"
print("mutable", x + 1, -x)
for i = 1, 2 do
  i = "8"
  print("assigned-loop", i + 2)
end
for i = 1, 2 do
  local function change() i = "9" end
  change()
  print("captured-loop", i + 2)
end
local t = setmetatable({}, {
  __add = function() return "add" end,
  __unm = function() return "neg" end
})
print("metamethod", t + 1, -t)
local events = ""
local function operand(label, value)
  events = events .. label
  return value
end
print("order", operand("a", "6") + operand("b", "2"), events)
print("module-ops", -5 % 3, 2 ^ 3, "4" * "3", -"7")
for i = "1", "2" do print("coerced-loop", i * 3) end
