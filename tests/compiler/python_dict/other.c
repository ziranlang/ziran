#include <zx.h>

static void zx_module_init(void) {
  Value v_put = zx_import("./writer.ts", "put");
  zxv_export("put", v_put);
  Value v_drop = zx_import("./writer.ts", "drop");
  zxv_export("drop", v_drop);
  Value v_wipe = zx_import("./writer.ts", "wipe");
  zxv_export("wipe", v_wipe);
  Value v_count = zx_import("./writer.ts", "count");
  zxv_export("count", v_count);
  Value v_fill = zx_import("./writer.ts", "fill");
  zxv_export("fill", v_fill);
  Value v_total = zx_import("./writer.ts", "total");
  zxv_export("total", v_total);
}
