-- Repeated source compilation, failed compilation rollback and binary loading
-- all mutate the same live program while earlier closures stay callable.
local retained = {}
for i = 1, 300 do
  local text = "return 'intern-" .. i .. "', " .. i
  local f = assert(loadstring(text))
  retained[i] = f
  local label, value = f()
  assert(label == "intern-" .. i and value == i)
  if i % 7 == 0 then
    local bad, message = loadstring("local x = 'rollback-" .. i .. "'; syntax error")
    assert(bad == nil and type(message) == "string")
  end
  if i % 13 == 0 then
    local binary = string.dump(f)
    local loaded = assert(loadstring(binary))
    -- Binary modules retain slots that their discarded initializer would
    -- write. Collect before calling the closure so every slot is scanned.
    collectgarbage("collect")
    assert(loaded() == label)
    assert(loadstring(text)() == label)
  end
end
for i = 1, 300 do
  local label, value = retained[i]()
  assert(label == "intern-" .. i and value == i)
end
print("PASS live source interning, rollback and binary loading")
