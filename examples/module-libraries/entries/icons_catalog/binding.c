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
  Value v_icon = zx_import("../../../../modules/icons/catalog.ts", "icon");
  zx_set(api, "icon", v_icon);
  zxv_export("icon", v_icon, "any");
  Value v_iconNamed = zx_import("../../../../modules/icons/catalog.ts", "iconNamed");
  zx_set(api, "iconNamed", v_iconNamed);
  zxv_export("iconNamed", v_iconNamed, "any");
  zxv_export("Library", api,
             "{ _isUndefined(value: any): boolean; icon: any; iconNamed: any }");
}
