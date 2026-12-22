#include <zx.h>

static void zx_module_init(void) {
  Value api = zx_object();
  zx_set(api, "join", zx_import("ziran/python-shlex/shlex", "join"));
  zx_set(api, "split", zx_import("ziran/python-shlex/shlex", "split"));
  zxv_export("Library", api);
}
