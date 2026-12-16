#include <zx.h>

static void zx_module_init(void) {
  Value api = zx_object();
  zx_set(api, "findall", zx_import("../../../../modules/python-re/re.c", "findall"));
  zxv_export("Library", api, "{ findall: any }");
}
