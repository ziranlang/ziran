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
  Value v_isObject = zx_import("../../../../modules/json/json.ts", "isObject");
  zx_set(api, "isObject", v_isObject);
  zxv_export("isObject", v_isObject, "any");
  Value v_mergeObject = zx_import("../../../../modules/json/json.ts", "mergeObject");
  zx_set(api, "mergeObject", v_mergeObject);
  zxv_export("mergeObject", v_mergeObject, "any");
  zxv_export("Library", api,
             "{ _isUndefined(value: any): boolean; isObject: any; mergeObject: any }");
}
