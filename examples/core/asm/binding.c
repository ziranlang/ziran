#include <zx.h>

static void zx_module_init(void) {
  Value assemble = zx_import("ziran/asm/asm.c", "assemble");
  zxv_export("assemble", assemble);
  zxv_export("Assembler", zx_props("assemble", assemble));
}
