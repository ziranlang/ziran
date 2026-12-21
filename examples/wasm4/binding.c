#include <zx.h>

static void zx_module_init(void) {
  Value cartridge = zx_object();
  zx_set(cartridge, "play", zx_import("ziran/wasm4", "play"));
  zx_set(cartridge, "update", zx_import("./cart.c", "update"));
  zx_set(cartridge, "start", zx_import("./cart.c", "start"));
  zxv_export("Cartridge", cartridge);
}
