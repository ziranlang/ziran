#include <zx.h>

static Value is_undefined(Value value) {
  return zx_bool(zxv_equal(value, zxv_undefined()));
}

static void zx_module_init(void) {
  Value api = zx_object();
  zx_set(api, "_isUndefined", zxv_callback(is_undefined));
  zxv_export("_isUndefined", zx_get(api, "_isUndefined"));
  zxv_export("_record", zx_get(zx_import("../../../python-libs/values.c", "Values"), "record"));
  Value v_Array = zx_import("../../../../modules/gdx/collections.c", "Array");
  zx_set(api, "Array", v_Array);
  zxv_export("Array", v_Array);
  Value v_ObjectIntMap =
      zx_import("../../../../modules/gdx/collections.c", "ObjectIntMap");
  zx_set(api, "ObjectIntMap", v_ObjectIntMap);
  zxv_export("ObjectIntMap", v_ObjectIntMap);
  zxv_export("Library", api);
}
