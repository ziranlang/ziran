local elf = require("elf.elf")
local obj = elf.writeFunction("answer", table.array(184, 42, 0, 0, 0, 195))
print(obj[19])
print(obj[66])
