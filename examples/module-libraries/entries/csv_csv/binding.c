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
  Value v_format = zx_import("../../../../modules/csv/csv.ts", "format");
  zx_set(api, "format", v_format);
  zxv_export("format", v_format, "any");
  Value v_parse = zx_import("../../../../modules/csv/csv.ts", "parse");
  zx_set(api, "parse", v_parse);
  zxv_export("parse", v_parse, "any");
  zxv_export("Library", api,
             "{ _isUndefined(value: any): boolean; format: any; parse: any }");
}
