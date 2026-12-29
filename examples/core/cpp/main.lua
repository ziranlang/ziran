local asm = require("cpp.assembly")
print(asm.preprocess("#define WIDTH 8\n#if WIDTH == 8\n.byte WIDTH\n#endif"))
