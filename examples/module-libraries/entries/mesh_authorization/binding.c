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
  Value v_identifier = zx_import("ziran/mesh/authorization", "identifier");
  zx_set(api, "identifier", v_identifier);
  zxv_export("identifier", v_identifier);
  Value v_lowerHex = zx_import("ziran/mesh/authorization", "lowerHex");
  zx_set(api, "lowerHex", v_lowerHex);
  zxv_export("lowerHex", v_lowerHex);
  Value v_ownerAuthorizationRoute =
      zx_import("ziran/mesh/authorization", "ownerAuthorizationRoute");
  zx_set(api, "ownerAuthorizationRoute", v_ownerAuthorizationRoute);
  zxv_export("ownerAuthorizationRoute", v_ownerAuthorizationRoute);
  Value v_wholeJson = zx_import("ziran/mesh/authorization", "wholeJson");
  zx_set(api, "wholeJson", v_wholeJson);
  zxv_export("wholeJson", v_wholeJson);
  zxv_export("Library", api);
}
