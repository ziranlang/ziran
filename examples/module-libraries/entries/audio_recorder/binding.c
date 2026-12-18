#include <zx.h>

static Value is_undefined(Value value) {
  return zx_bool(zxv_equal(value, zxv_undefined()));
}

static void zx_module_init(void) {
  Value api = zx_object();
  zx_set(api, "_isUndefined", zxv_callback(is_undefined));
  zxv_export("_isUndefined", zx_get(api, "_isUndefined"));
  zxv_export("_record", zx_get(zx_import("../../../python-libs/values.c", "Values"), "record"));
  Value v_recordingState =
      zx_import("../../../../modules/audio/recorder.ts", "recordingState");
  zx_set(api, "recordingState", v_recordingState);
  zxv_export("recordingState", v_recordingState);
  zxv_export("Library", api);
}
