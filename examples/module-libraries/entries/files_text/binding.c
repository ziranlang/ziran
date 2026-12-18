#include <zx.h>

static Value is_undefined(Value value) {
  return zx_bool(zxv_equal(value, zxv_undefined()));
}

static void zx_module_init(void) {
  Value api = zx_object();
  zx_set(api, "_isUndefined", zxv_callback(is_undefined));
  zxv_export("_isUndefined", zx_get(api, "_isUndefined"));
  zxv_export("_record", zx_get(zx_import("../../../python-libs/values.c", "Values"), "record"));
  Value v_cancel = zx_import("../../../../modules/files/text.ts", "cancel");
  zx_set(api, "cancel", v_cancel);
  zxv_export("cancel", v_cancel);
  Value v_openText = zx_import("../../../../modules/files/text.ts", "openText");
  zx_set(api, "openText", v_openText);
  zxv_export("openText", v_openText);
  Value v_poll = zx_import("../../../../modules/files/text.ts", "poll");
  zx_set(api, "poll", v_poll);
  zxv_export("poll", v_poll);
  Value v_saveText = zx_import("../../../../modules/files/text.ts", "saveText");
  zx_set(api, "saveText", v_saveText);
  zxv_export("saveText", v_saveText);
  zxv_export("Library", api);
}
