local bridge = require("./binary-echo.ts")
local bytes = string.char(0, 128, 192, 255, 195, 169)
assert(bridge.echo(bytes) == bytes)
local utf8 = "café😀"
assert(bridge.echo(utf8) == utf8)
print("PASS Lua to TS binary arguments and results")
