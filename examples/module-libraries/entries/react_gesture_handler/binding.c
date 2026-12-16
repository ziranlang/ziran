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
  Value _fixture_react_inputs_ts_mount = zx_import("../../react-inputs.ts", "mount");
  zx_set(api, "_fixture_react_inputs_ts_mount", _fixture_react_inputs_ts_mount);
  zxv_export("_fixture_react_inputs_ts_mount", _fixture_react_inputs_ts_mount, "any");
  zx_set(api, "_cell", zx_import("../../state.c", "cell"));
  zxv_export("_cell", zx_get(api, "_cell"), "(initial: any) => any");
  Value v_Gesture = zx_import("../../../../modules/react/gesture-handler.c", "Gesture");
  zx_set(api, "Gesture", v_Gesture);
  zxv_export("Gesture", v_Gesture, "any");
  Value v_GestureDetector =
      zx_import("../../../../modules/react/gesture-handler.c", "GestureDetector");
  zx_set(api, "GestureDetector", v_GestureDetector);
  zxv_export("GestureDetector", v_GestureDetector, "any");
  Value v_GestureHandlerRootView = zx_import(
      "../../../../modules/react/gesture-handler.c", "GestureHandlerRootView");
  zx_set(api, "GestureHandlerRootView", v_GestureHandlerRootView);
  zxv_export("GestureHandlerRootView", v_GestureHandlerRootView, "any");
  zxv_export("Library", api,
             "{ _isUndefined(value: any): boolean; _cell(initial: any): any; Gesture: "
             "any; GestureDetector: any; GestureHandlerRootView: any; "
             "_fixture_react_inputs_ts_mount: any }");
}
