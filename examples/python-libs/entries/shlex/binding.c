#include <zx.h>

static void zx_module_init(void) {
  Value api = zx_object();
  zx_set(api, "join", zx_import("../../../../modules/python-shlex/shlex.c", "join"));
  zx_set(api, "split", zx_import("../../../../modules/python-shlex/shlex.c", "split"));
  zxv_export("Library", api, "{ join: any; split: any }");
}
