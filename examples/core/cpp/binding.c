#include <zx.h>

static void zx_module_init(void) {
  Value preprocess = zx_import("ziran/cpp/assembly.c", "preprocess");
  zxv_export("preprocess", preprocess);
  zxv_export("Assembly", zx_props("preprocess", preprocess));
}
