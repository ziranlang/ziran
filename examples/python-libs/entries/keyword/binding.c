#include <zx.h>

static void zx_module_init(void) {
  Value api = zx_object();
  zx_set(api, "iskeyword", zx_import("ziran/python-keyword/keyword", "iskeyword"));
  zxv_export("Library", api);
}
