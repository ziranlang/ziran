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
  Value v_createMimeDatabase = zx_import("ziran/http/mime", "createMimeDatabase");
  zx_set(api, "createMimeDatabase", v_createMimeDatabase);
  zxv_export("createMimeDatabase", v_createMimeDatabase);
  Value v_preferredMimeType = zx_import("ziran/http/mime", "preferredMimeType");
  zx_set(api, "preferredMimeType", v_preferredMimeType);
  zxv_export("preferredMimeType", v_preferredMimeType);
  zxv_export("Library", api);
}
