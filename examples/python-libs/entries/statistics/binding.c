#include <zx.h>

static void zx_module_init(void) {
  Value api = zx_object();
  zx_set(api, "mean",
         zx_import("../../../../modules/python-statistics/statistics.c", "mean"));
  zxv_export("Library", api, "{ mean: any }");
}
