#include <zx.h>

static Value is_undefined(Value value) {
  return zx_bool(zxv_equal(value, zxv_undefined()));
}

static void zx_module_init(void) {
  Value api = zx_object();
  zx_set(api, "_isUndefined", zxv_callback(is_undefined));
  zxv_export("_isUndefined", zx_get(api, "_isUndefined"));
  zxv_export("_record", zx_get(zx_import("../../../python-libs/values.c", "Values"), "record"));
  Value v_gunzipSync = zx_import("../../../../modules/zip/zlib.c", "gunzipSync");
  zx_set(api, "gunzipSync", v_gunzipSync);
  zxv_export("gunzipSync", v_gunzipSync);
  Value v_gzipSync = zx_import("../../../../modules/zip/zlib.c", "gzipSync");
  zx_set(api, "gzipSync", v_gzipSync);
  zxv_export("gzipSync", v_gzipSync);
  zxv_export("Library", api);
}
