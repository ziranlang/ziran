-- Compiled separately. Only non-Lua dependencies enter this image. Stock
-- LÖVE owns the window, event loop, Lua gameplay and all game drawing.
-- conf.lua opens the Lua host. The service entry must not start a second event loop.
local host = assert(_G.love, "Shovey conf.lua did not initialize LÖVE")
SHOVEY_PROVIDERS = {
  ["ziran/crypto/sha256"] = require("ziran/crypto/sha256"),
  ["ziran/http/text"] = require("ziran/http/text"),
  ["game/i18n/localize"] = require("./game/i18n/localize"),
  ["game/i18n/catalogs"] = require("./game/i18n/catalogs"),
  ["waozi/entity/hosted"] = require("waozi/entity/hosted"),
  ["waozi/grants/grants"] = require("waozi/grants/grants"),
  ["ziran/love/ui"] = require("ziran/love/ui"),
  ["game/platform.ts"] = require("./game/platform.ts"),
  ["game/island_guest.ts"] = require("./game/island_guest.ts"),
  filesystem = host.filesystem,
  system = host.system,
}
