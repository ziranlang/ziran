#include <zx.h>

static void zx_module_init(void) {
  Value api = zx_object();
  zx_set(api, "escape", zx_import("../../../../modules/python-html/html.c", "escape"));
  zxv_export("Library", api, "{ escape: any }");
}
