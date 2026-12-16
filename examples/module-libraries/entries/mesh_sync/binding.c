#include <zx.h>

static Value is_undefined(Value value) {
  return zx_bool(zxv_equal(value, zxv_undefined()));
}

static void zx_module_init(void) {
  Value api = zx_object();
  zx_set(api, "_isUndefined", zxv_callback(is_undefined));
  zxv_export("_isUndefined", zx_get(api, "_isUndefined"), "(value: any) => boolean");
  zxv_export("_record",
             zx_get(zx_import("../../../python-libs/values.c", "Values"), "record"),
             "(...pairs: any[]) => any");
  Value v_cursorAfter = zx_import("../../../../modules/mesh/sync.ts", "cursorAfter");
  zx_set(api, "cursorAfter", v_cursorAfter);
  zxv_export("cursorAfter", v_cursorAfter, "any");
  Value v_parseRecordCursor =
      zx_import("../../../../modules/mesh/sync.ts", "parseRecordCursor");
  zx_set(api, "parseRecordCursor", v_parseRecordCursor);
  zxv_export("parseRecordCursor", v_parseRecordCursor, "any");
  zxv_export("Library", api,
             "{ _isUndefined(value: any): boolean; cursorAfter: any; "
             "parseRecordCursor: any }");
}
