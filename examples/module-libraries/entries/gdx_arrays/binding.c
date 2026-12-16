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
  Value v_BooleanArray = zx_import("../../../../modules/gdx/arrays.c", "BooleanArray");
  zx_set(api, "BooleanArray", v_BooleanArray);
  zxv_export("BooleanArray", v_BooleanArray, "any");
  Value v_CharArray = zx_import("../../../../modules/gdx/arrays.c", "CharArray");
  zx_set(api, "CharArray", v_CharArray);
  zxv_export("CharArray", v_CharArray, "any");
  Value v_IntArray = zx_import("../../../../modules/gdx/arrays.c", "IntArray");
  zx_set(api, "IntArray", v_IntArray);
  zxv_export("IntArray", v_IntArray, "any");
  zxv_export("Library", api,
             "{ _isUndefined(value: any): boolean; BooleanArray: any; CharArray: any; "
             "IntArray: any }");
}
