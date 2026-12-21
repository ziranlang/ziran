local wasm4 = require("ziran/wasm4")
local cart = require("./cart.c")
wasm4.play("orbit", cart.update, cart.start)
