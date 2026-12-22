#include <zx.h>

static Value is_undefined(Value value) {
  return zx_bool(zxv_equal(value, zxv_undefined()));
}

static void zx_module_init(void) {
  Value api = zx_object();
  zx_set(api, "_isUndefined", zxv_callback(is_undefined));
  zxv_export("_isUndefined", zx_get(api, "_isUndefined"));
  zxv_export("_record",
             zx_get(zx_import("../../../python-libs/values.c", "Values"), "record"));
  Value v_bookletPartIndices =
      zx_import("../../../../modules/print/booklet.ts", "bookletPartIndices");
  zx_set(api, "bookletPartIndices", v_bookletPartIndices);
  zxv_export("bookletPartIndices", v_bookletPartIndices);
  Value v_bookletSides =
      zx_import("../../../../modules/print/booklet.ts", "bookletSides");
  zx_set(api, "bookletSides", v_bookletSides);
  zxv_export("bookletSides", v_bookletSides);
  zxv_export("Library", api);
}
