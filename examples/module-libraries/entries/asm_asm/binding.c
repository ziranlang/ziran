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
  Value v_assemble = zx_import("ziran/asm/asm", "assemble");
  zx_set(api, "assemble", v_assemble);
  zxv_export("assemble", v_assemble);
  Value v_assembleCoff = zx_import("ziran/asm/asm", "assembleCoff");
  zx_set(api, "assembleCoff", v_assembleCoff);
  zxv_export("assembleCoff", v_assembleCoff);
  zxv_export("Library", api);
}
