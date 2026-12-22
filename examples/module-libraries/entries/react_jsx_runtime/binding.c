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
  Value v_Fragment = zx_import("../../../../modules/react/jsx-runtime.c", "Fragment");
  zx_set(api, "Fragment", v_Fragment);
  zxv_export("Fragment", v_Fragment);
  Value v_jsx = zx_import("../../../../modules/react/jsx-runtime.c", "jsx");
  zx_set(api, "jsx", v_jsx);
  zxv_export("jsx", v_jsx);
  Value v_jsxs = zx_import("../../../../modules/react/jsx-runtime.c", "jsxs");
  zx_set(api, "jsxs", v_jsxs);
  zxv_export("jsxs", v_jsxs);
  zxv_export("Library", api);
}
