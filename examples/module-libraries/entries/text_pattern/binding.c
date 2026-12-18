#include <zx.h>

static Value is_undefined(Value value) {
  return zx_bool(zxv_equal(value, zxv_undefined()));
}

static void zx_module_init(void) {
  Value api = zx_object();
  zx_set(api, "_isUndefined", zxv_callback(is_undefined));
  zxv_export("_isUndefined", zx_get(api, "_isUndefined"));
  zxv_export("_record", zx_get(zx_import("../../../python-libs/values.c", "Values"), "record"));
  Value _fixture_callbacks_c_attempt = zx_import("../../callbacks.c", "attempt");
  zx_set(api, "_fixture_callbacks_c_attempt", _fixture_callbacks_c_attempt);
  zxv_export("_fixture_callbacks_c_attempt", _fixture_callbacks_c_attempt);
  Value v_matchAt = zx_import("../../../../modules/text/pattern.c", "matchAt");
  zx_set(api, "matchAt", v_matchAt);
  zxv_export("matchAt", v_matchAt);
  zxv_export("Library", api);
}
