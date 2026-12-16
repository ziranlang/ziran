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
  Value _fixture_react_inputs_ts_bind = zx_import("../../react-inputs.ts", "bind");
  zx_set(api, "_fixture_react_inputs_ts_bind", _fixture_react_inputs_ts_bind);
  zxv_export("_fixture_react_inputs_ts_bind", _fixture_react_inputs_ts_bind, "any");
  Value _fixture_react_inputs_ts_mount = zx_import("../../react-inputs.ts", "mount");
  zx_set(api, "_fixture_react_inputs_ts_mount", _fixture_react_inputs_ts_mount);
  zxv_export("_fixture_react_inputs_ts_mount", _fixture_react_inputs_ts_mount, "any");
  Value v_SafeAreaProvider =
      zx_import("../../../../modules/react/safe-area.c", "SafeAreaProvider");
  zx_set(api, "SafeAreaProvider", v_SafeAreaProvider);
  zxv_export("SafeAreaProvider", v_SafeAreaProvider, "any");
  Value v_SafeAreaView =
      zx_import("../../../../modules/react/safe-area.c", "SafeAreaView");
  zx_set(api, "SafeAreaView", v_SafeAreaView);
  zxv_export("SafeAreaView", v_SafeAreaView, "any");
  Value v_useSafeAreaFrame =
      zx_import("../../../../modules/react/safe-area.c", "useSafeAreaFrame");
  zx_set(api, "useSafeAreaFrame", v_useSafeAreaFrame);
  zxv_export("useSafeAreaFrame", v_useSafeAreaFrame, "any");
  zxv_export("Library", api,
             "{ _isUndefined(value: any): boolean; SafeAreaProvider: any; "
             "SafeAreaView: any; useSafeAreaFrame: any; _fixture_react_inputs_ts_bind: "
             "any; _fixture_react_inputs_ts_mount: any }");
}
