local hex = require("bytes.hex")
local encoding = require("bytes.encoding")

local text = hex.encodeHex(table.array(0, 15, 128, 255))
print(text)
local bytes = hex.decodeHex(text)
print(bytes[3])
local decoded = encoding.decodeUtf16(table.array(65, 0, 233, 0, 61, 216, 0, 222), true)
if decoded.ok then
  print(decoded.text)
end
local invalid = encoding.decodeUtf16(table.array(0, 216), true)
print(invalid.code)
