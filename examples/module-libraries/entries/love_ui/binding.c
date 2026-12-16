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
  Value v_close = zx_import("../../../../modules/love/ui.ts", "close");
  zx_set(api, "close", v_close);
  zxv_export("close", v_close, "any");
  Value v_isOpen = zx_import("../../../../modules/love/ui.ts", "isOpen");
  zx_set(api, "isOpen", v_isOpen);
  zxv_export("isOpen", v_isOpen, "any");
  Value v_open = zx_import("../../../../modules/love/ui.ts", "open");
  zx_set(api, "open", v_open);
  zxv_export("open", v_open, "any");
  zxv_export(
      "Library", api,
      "{ _isUndefined(value: any): boolean; close: any; isOpen: any; open: any }");
}
