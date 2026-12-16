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
  Value v_identifier =
      zx_import("../../../../modules/mesh/authorization.ts", "identifier");
  zx_set(api, "identifier", v_identifier);
  zxv_export("identifier", v_identifier, "any");
  Value v_lowerHex = zx_import("../../../../modules/mesh/authorization.ts", "lowerHex");
  zx_set(api, "lowerHex", v_lowerHex);
  zxv_export("lowerHex", v_lowerHex, "any");
  Value v_ownerAuthorizationRoute =
      zx_import("../../../../modules/mesh/authorization.ts", "ownerAuthorizationRoute");
  zx_set(api, "ownerAuthorizationRoute", v_ownerAuthorizationRoute);
  zxv_export("ownerAuthorizationRoute", v_ownerAuthorizationRoute, "any");
  Value v_wholeJson =
      zx_import("../../../../modules/mesh/authorization.ts", "wholeJson");
  zx_set(api, "wholeJson", v_wholeJson);
  zxv_export("wholeJson", v_wholeJson, "any");
  zxv_export("Library", api,
             "{ _isUndefined(value: any): boolean; identifier: any; lowerHex: any; "
             "ownerAuthorizationRoute: any; wholeJson: any }");
}
