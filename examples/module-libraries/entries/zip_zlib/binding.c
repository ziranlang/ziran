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
  Value v_gunzipSync = zx_import("../../../../modules/zip/zlib.c", "gunzipSync");
  zx_set(api, "gunzipSync", v_gunzipSync);
  zxv_export("gunzipSync", v_gunzipSync, "any");
  Value v_gzipSync = zx_import("../../../../modules/zip/zlib.c", "gzipSync");
  zx_set(api, "gzipSync", v_gzipSync);
  zxv_export("gzipSync", v_gzipSync, "any");
  zxv_export("Library", api,
             "{ _isUndefined(value: any): boolean; gunzipSync: any; gzipSync: any }");
}
