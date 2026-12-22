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
  Value _fixture____python_libs_values_c_get =
      zx_import("../../../python-libs/values.c", "get");
  zx_set(api, "_fixture____python_libs_values_c_get",
         _fixture____python_libs_values_c_get);
  zxv_export("_fixture____python_libs_values_c_get",
             _fixture____python_libs_values_c_get);
  Value _fixture_callbacks_c_attempt = zx_import("../../callbacks.c", "attempt");
  zx_set(api, "_fixture_callbacks_c_attempt", _fixture_callbacks_c_attempt);
  zxv_export("_fixture_callbacks_c_attempt", _fixture_callbacks_c_attempt);
  Value _fixture_callbacks_c_raiseValue = zx_import("../../callbacks.c", "raiseValue");
  zx_set(api, "_fixture_callbacks_c_raiseValue", _fixture_callbacks_c_raiseValue);
  zxv_export("_fixture_callbacks_c_raiseValue", _fixture_callbacks_c_raiseValue);
  zx_set(api, "_cell", zx_import("../../state.c", "cell"));
  zxv_export("_cell", zx_get(api, "_cell"));
  Value v_read = zx_import("ziran/json/reader", "read");
  zx_set(api, "read", v_read);
  zxv_export("read", v_read);
  zxv_export("Library", api);
}
