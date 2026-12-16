#include <zx.h>

static void zx_module_init(void) {
  Value api = zx_object();
  zx_set(api, "partial",
         zx_import("../../../../modules/python-itertools/functools.c", "partial"));
  zxv_export("Library", api, "{ partial: any }");
}
