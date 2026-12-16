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
  Value v_cloneElement = zx_import("../../../../modules/react/index.c", "cloneElement");
  zx_set(api, "cloneElement", v_cloneElement);
  zxv_export("cloneElement", v_cloneElement, "any");
  Value v_createElement =
      zx_import("../../../../modules/react/index.c", "createElement");
  zx_set(api, "createElement", v_createElement);
  zxv_export("createElement", v_createElement, "any");
  Value v_isValidElement =
      zx_import("../../../../modules/react/index.c", "isValidElement");
  zx_set(api, "isValidElement", v_isValidElement);
  zxv_export("isValidElement", v_isValidElement, "any");
  zxv_export("Library", api,
             "{ _isUndefined(value: any): boolean; cloneElement: any; createElement: "
             "any; isValidElement: any }");
}
