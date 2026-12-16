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
  Value _fixture_ui_inputs_ts_timePickerState =
      zx_import("../../ui-inputs.ts", "timePickerState");
  zx_set(api, "_fixture_ui_inputs_ts_timePickerState",
         _fixture_ui_inputs_ts_timePickerState);
  zxv_export("_fixture_ui_inputs_ts_timePickerState",
             _fixture_ui_inputs_ts_timePickerState, "any");
  zx_set(api, "_cell", zx_import("../../state.c", "cell"));
  zxv_export("_cell", zx_get(api, "_cell"), "(initial: any) => any");
  Value v_TimePicker =
      zx_import("../../../../modules/ui/time-picker.tsx", "TimePicker");
  zx_set(api, "TimePicker", v_TimePicker);
  zxv_export("TimePicker", v_TimePicker, "any");
  zxv_export("Library", api,
             "{ _isUndefined(value: any): boolean; _cell(initial: any): any; "
             "TimePicker: any; _fixture_ui_inputs_ts_timePickerState: any }");
}
