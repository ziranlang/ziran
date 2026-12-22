#include <zx.h>

static void zx_module_init(void) {
  Value api = zx_object();
  zx_set(api, "quote", zx_import("ziran/python-urllib/urllib_parse", "quote"));
  zxv_export("Library", api);
}
