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
  Value v_cancel = zx_import("ziran/ocr/ocr", "cancel");
  zx_set(api, "cancel", v_cancel);
  zxv_export("cancel", v_cancel);
  Value v_extract = zx_import("ziran/ocr/ocr", "extract");
  zx_set(api, "extract", v_extract);
  zxv_export("extract", v_extract);
  Value v_poll = zx_import("ziran/ocr/ocr", "poll");
  zx_set(api, "poll", v_poll);
  zxv_export("poll", v_poll);
  Value v_recognize = zx_import("ziran/ocr/ocr", "recognize");
  zx_set(api, "recognize", v_recognize);
  zxv_export("recognize", v_recognize);
  zxv_export("Library", api);
}
