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
  Value v_joinUrl = zx_import("../../../../modules/mesh/url.ts", "joinUrl");
  zx_set(api, "joinUrl", v_joinUrl);
  zxv_export("joinUrl", v_joinUrl, "any");
  Value v_joinWebSocketUrl =
      zx_import("../../../../modules/mesh/url.ts", "joinWebSocketUrl");
  zx_set(api, "joinWebSocketUrl", v_joinWebSocketUrl);
  zxv_export("joinWebSocketUrl", v_joinWebSocketUrl, "any");
  Value v_normalizeUrl = zx_import("../../../../modules/mesh/url.ts", "normalizeUrl");
  zx_set(api, "normalizeUrl", v_normalizeUrl);
  zxv_export("normalizeUrl", v_normalizeUrl, "any");
  Value v_urlValid = zx_import("../../../../modules/mesh/url.ts", "urlValid");
  zx_set(api, "urlValid", v_urlValid);
  zxv_export("urlValid", v_urlValid, "any");
  zxv_export("Library", api,
             "{ _isUndefined(value: any): boolean; joinUrl: any; joinWebSocketUrl: "
             "any; normalizeUrl: any; urlValid: any }");
}
