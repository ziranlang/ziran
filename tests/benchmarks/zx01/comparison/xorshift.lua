local rounds = tonumber(arg[2])
local bit = require('bit')
local x, sum = 1, 0
for i = 0, rounds - 1 do
  x = bit.band(bit.bxor(x, bit.lshift(x, 7)), 65535)
  x = bit.band(bit.bxor(x, bit.rshift(x, 9)), 65535)
  x = bit.band(bit.bxor(x, bit.lshift(x, 8)), 65535)
  sum = bit.band(sum + x + i, 65535)
end
io.write(string.format('%04x%04x\n', x, sum))
