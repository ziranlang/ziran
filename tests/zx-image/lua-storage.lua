print("outer", type(ipairs), type(table), type(print))
local function inspect(...)
  print("inner", type(ipairs), type(table), type(print))
  local values = {...}
  print("values", values[1], values[2], #values)
  local total = 0
  for _, value in ipairs(values) do total = total + value end
  return total
end
print("sum", inspect(1, 2, 3, 4))
local target = setmetatable({}, {__call = function(self, n)
  if n == 0 then return 42 end
  return self(n - 1)
end})
print("tail", target(10000))
