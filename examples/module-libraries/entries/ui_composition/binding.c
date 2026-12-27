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
  Value v_composeView = zx_import("ziran/ui/composition", "composeView");
  zx_set(api, "composeView", v_composeView);
  zxv_export("composeView", v_composeView);
  Value v_createComposition = zx_import("ziran/ui/composition", "createComposition");
  zx_set(api, "createComposition", v_createComposition);
  zxv_export("createComposition", v_createComposition);
  Value v_disposeComposition = zx_import("ziran/ui/composition", "disposeComposition");
  zx_set(api, "disposeComposition", v_disposeComposition);
  zxv_export("disposeComposition", v_disposeComposition);
  Value v_mutableState = zx_import("ziran/ui/composition", "mutableState");
  zx_set(api, "mutableState", v_mutableState);
  zxv_export("mutableState", v_mutableState);
  Value v_readState = zx_import("ziran/ui/composition", "readState");
  zx_set(api, "readState", v_readState);
  zxv_export("readState", v_readState);
  Value v_writeState = zx_import("ziran/ui/composition", "writeState");
  zx_set(api, "writeState", v_writeState);
  zxv_export("writeState", v_writeState);
  zxv_export("Library", api);
}
