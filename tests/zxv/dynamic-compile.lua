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

-- Malformed binary chunks fail through the same nil+message channel as the
-- text frontend: both paths funnel into one failure helper, so the returned
-- nil kind matches the frontend's.
local badbin, binmsg = loadstring("\27ZXL1" .. "garbage")
assert(badbin == nil and type(binmsg) == "string")

-- pcall catches dump refusals across the dynamic provider boundary instead of
-- aborting the image: an undumpable native receiver, a non-function argument
-- and a refusal raised through an intervening closure all return a status.
assert(type(string.dump(retained[1])) == "string")
local ok, err = pcall(string.dump, print)
assert(not ok and type(err) == "string")
local okwrap, errwrap = pcall(function() return string.dump(print) end)
assert(not okwrap and type(errwrap) == "string")
print("PASS live source interning, rollback, binary loading and dump errors")
