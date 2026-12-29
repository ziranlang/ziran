#include <zx.h>

static void zx_module_init(void) {
  Value writer = zx_import("ziran/elf/elf.c", "writeFunction");
  zxv_export("writeFunction", writer);
  zxv_export("Elf", zx_props("writeFunction", writer));
}
