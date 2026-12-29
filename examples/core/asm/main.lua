local assembler = require("asm.asm")
local obj = assembler.assemble(".globl answer\nanswer: mov $42, %eax\nret\n")
print(obj[19])
print(obj[66])
