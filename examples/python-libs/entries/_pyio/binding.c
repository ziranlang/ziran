#include <zx.h>

static void zx_module_init(void) {
  Value api = zx_object();
  zx_set(api, "BytesIO", zx_import("ziran/python-io/pyio", "BytesIO"));
  zxv_export("Library", api);
}
