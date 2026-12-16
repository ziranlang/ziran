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
  Value v_Keys = zx_import("../../../../modules/gdx/contracts.c", "Keys");
  zx_set(api, "Keys", v_Keys);
  zxv_export("Keys", v_Keys, "any");
  Value v_Touchable = zx_import("../../../../modules/gdx/contracts.c", "Touchable");
  zx_set(api, "Touchable", v_Touchable);
  zxv_export("Touchable", v_Touchable, "any");
  zxv_export("Library", api,
             "{ _isUndefined(value: any): boolean; Keys: any; Touchable: any }");
}
