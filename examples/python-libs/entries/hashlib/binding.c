#include <zx.h>

static void zx_module_init(void) {
  Value api = zx_object();
  zx_set(api, "sha256", zx_import("../../../../modules/python/hashlib.c", "sha256"));
  zxv_export("Library", api, "{ sha256: any }");
}
