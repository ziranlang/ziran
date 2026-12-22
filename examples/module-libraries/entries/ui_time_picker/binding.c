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
  Value _fixture_ui_inputs_ts_timePickerState =
      zx_import("../../ui-inputs.ts", "timePickerState");
  zx_set(api, "_fixture_ui_inputs_ts_timePickerState",
         _fixture_ui_inputs_ts_timePickerState);
  zxv_export("_fixture_ui_inputs_ts_timePickerState",
             _fixture_ui_inputs_ts_timePickerState);
  zx_set(api, "_cell", zx_import("../../state.c", "cell"));
  zxv_export("_cell", zx_get(api, "_cell"));
  Value v_TimePicker = zx_import("ziran/ui/time-picker", "TimePicker");
  zx_set(api, "TimePicker", v_TimePicker);
  zxv_export("TimePicker", v_TimePicker);
  zxv_export("Library", api);
}
