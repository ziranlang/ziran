local Raylib = require("../../modules/raylib/raylib.c").Raylib

return function(step)
  return Raylib.ColorLerpRGBA(0x153967ff, 0x64efbaff, step / 8.0)
end
