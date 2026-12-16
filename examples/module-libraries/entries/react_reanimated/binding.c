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
  Value v_cancelAnimation =
      zx_import("../../../../modules/react/reanimated.c", "cancelAnimation");
  zx_set(api, "cancelAnimation", v_cancelAnimation);
  zxv_export("cancelAnimation", v_cancelAnimation, "any");
  Value v_makeMutable =
      zx_import("../../../../modules/react/reanimated.c", "makeMutable");
  zx_set(api, "makeMutable", v_makeMutable);
  zxv_export("makeMutable", v_makeMutable, "any");
  zxv_export(
      "Library", api,
      "{ _isUndefined(value: any): boolean; cancelAnimation: any; makeMutable: any }");
}
