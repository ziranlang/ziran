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
  Value _fixture____python_libs_values_c_get =
      zx_import("../../../python-libs/values.c", "get");
  zx_set(api, "_fixture____python_libs_values_c_get",
         _fixture____python_libs_values_c_get);
  zxv_export("_fixture____python_libs_values_c_get",
             _fixture____python_libs_values_c_get, "any");
  Value _fixture_callbacks_c_attempt = zx_import("../../callbacks.c", "attempt");
  zx_set(api, "_fixture_callbacks_c_attempt", _fixture_callbacks_c_attempt);
  zxv_export("_fixture_callbacks_c_attempt", _fixture_callbacks_c_attempt, "any");
  Value _fixture_callbacks_c_raiseValue = zx_import("../../callbacks.c", "raiseValue");
  zx_set(api, "_fixture_callbacks_c_raiseValue", _fixture_callbacks_c_raiseValue);
  zxv_export("_fixture_callbacks_c_raiseValue", _fixture_callbacks_c_raiseValue, "any");
  zx_set(api, "_cell", zx_import("../../state.c", "cell"));
  zxv_export("_cell", zx_get(api, "_cell"), "(initial: any) => any");
  Value v_read = zx_import("../../../../modules/json/reader.c", "read");
  zx_set(api, "read", v_read);
  zxv_export("read", v_read, "any");
  zxv_export(
      "Library", api,
      "{ _isUndefined(value: any): boolean; _cell(initial: any): any; read: any; "
      "_fixture____python_libs_values_c_get: any; _fixture_callbacks_c_attempt: any; "
      "_fixture_callbacks_c_raiseValue: any }");
}
