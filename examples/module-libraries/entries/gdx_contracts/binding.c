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
  Value v_Justify = zx_import("ziran/gdx/contracts", "Justify");
  zx_set(api, "Justify", v_Justify);
  zxv_export("Justify", v_Justify);
  Value v_Keys = zx_import("ziran/gdx/contracts", "Keys");
  zx_set(api, "Keys", v_Keys);
  zxv_export("Keys", v_Keys);
  Value v_OutputType = zx_import("ziran/gdx/contracts", "OutputType");
  zx_set(api, "OutputType", v_OutputType);
  zxv_export("OutputType", v_OutputType);
  Value v_Touchable = zx_import("ziran/gdx/contracts", "Touchable");
  zx_set(api, "Touchable", v_Touchable);
  zxv_export("Touchable", v_Touchable);
  zxv_export("Library", api);
}
