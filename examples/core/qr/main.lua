local qr = require("qr.encode")

local code = qr.encode("Ziran core", "M")
if code.ok then
  print(code.size)
  print(#code.modules)
else
  print(code.error)
end
