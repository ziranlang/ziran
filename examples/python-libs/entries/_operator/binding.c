#include <zx.h>

static void zx_module_init(void) {
  Value api = zx_object();
  zx_set(api, "itemgetter",
         zx_import("../../../../modules/python-itertools/operator.c", "itemgetter"));
  zx_set(api, "mul",
         zx_import("../../../../modules/python-itertools/operator.c", "mul"));
  zxv_export("Library", api, "{ itemgetter: any; mul: any }");
}
