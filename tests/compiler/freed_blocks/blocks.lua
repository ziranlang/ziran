local COUNT = 50000
local function used() collectgarbage() return collectgarbage("count") end
local function fill()
  do local list = {} for i = 1, COUNT do list[i] = {i} end end
  return used()
end
local function clear()
  local list = {} for i = 1, COUNT do list[i] = {i} end
  list = nil
  return used()
end
local function branch(big)
  local none = nil
  local list = none
  if big then list = {} for i = 1, COUNT do list[i] = {i} end end
  list = none
  return used() + (list == nil and 0 or 1e9)
end
local before = used()
print("fill", fill() < before + 1000)
print("clear", clear() < before + 1000)
print("branch", branch(true) < before + 1000)
do local list = {} for i = 1, COUNT do list[i] = {i} end end
print("file", used() < before + 1000)
