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
  Value v_normalizeIxdtf = zx_import("ziran/time/rfc3339", "normalizeIxdtf");
  zx_set(api, "normalizeIxdtf", v_normalizeIxdtf);
  zxv_export("normalizeIxdtf", v_normalizeIxdtf);
  Value v_normalizeRfc3339 = zx_import("ziran/time/rfc3339", "normalizeRfc3339");
  zx_set(api, "normalizeRfc3339", v_normalizeRfc3339);
  zxv_export("normalizeRfc3339", v_normalizeRfc3339);
  Value v_parseRfc3339 = zx_import("ziran/time/rfc3339", "parseRfc3339");
  zx_set(api, "parseRfc3339", v_parseRfc3339);
  zxv_export("parseRfc3339", v_parseRfc3339);
  zxv_export("Library", api);
}
