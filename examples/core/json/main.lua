local reader = require("json.reader")
local json = require("json.json")

local function update(text)
  local check = reader.read(text)
  if not check.ok then
    print(check.code .. " " .. tostring(check.offset))
    return
  end
  if not json.isObject(check.value) then
    print("Expected a settings object")
    return
  end
  local saved = table.torecord({ theme = "dark", size = 12 })
  local updated = json.mergeObject(saved, check.value)
  print(updated.theme .. " " .. tostring(updated.size))
end

update('{"size":16,}')
update('{"size":16}')
local exact = reader.read('{"id":123456789012345678901}', table.torecord({
  onNumber = function(text) return text end
}))
if exact.ok then
  print(exact.value.id)
end
