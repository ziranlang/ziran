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
  Value v_cursorAfter = zx_import("ziran/mesh/sync", "cursorAfter");
  zx_set(api, "cursorAfter", v_cursorAfter);
  zxv_export("cursorAfter", v_cursorAfter);
  Value v_parseRecordCursor = zx_import("ziran/mesh/sync", "parseRecordCursor");
  zx_set(api, "parseRecordCursor", v_parseRecordCursor);
  zxv_export("parseRecordCursor", v_parseRecordCursor);
  zxv_export("Library", api);
}
