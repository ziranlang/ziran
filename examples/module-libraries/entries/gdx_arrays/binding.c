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
  Value v_BooleanArray = zx_import("ziran/gdx/arrays", "BooleanArray");
  zx_set(api, "BooleanArray", v_BooleanArray);
  zxv_export("BooleanArray", v_BooleanArray);
  Value v_CharArray = zx_import("ziran/gdx/arrays", "CharArray");
  zx_set(api, "CharArray", v_CharArray);
  zxv_export("CharArray", v_CharArray);
  Value v_IntArray = zx_import("ziran/gdx/arrays", "IntArray");
  zx_set(api, "IntArray", v_IntArray);
  zxv_export("IntArray", v_IntArray);
  Value v_LongArray = zx_import("ziran/gdx/arrays", "LongArray");
  zx_set(api, "LongArray", v_LongArray);
  zxv_export("LongArray", v_LongArray);
  zxv_export("Library", api);
}
