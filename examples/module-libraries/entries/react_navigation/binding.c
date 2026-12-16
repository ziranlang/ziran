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
  zx_set(api, "_cell", zx_import("../../state.c", "cell"));
  zxv_export("_cell", zx_get(api, "_cell"), "(initial: any) => any");
  Value v_NavigationContainer =
      zx_import("../../../../modules/react/navigation.c", "NavigationContainer");
  zx_set(api, "NavigationContainer", v_NavigationContainer);
  zxv_export("NavigationContainer", v_NavigationContainer, "any");
  Value v_createNativeStackNavigator =
      zx_import("../../../../modules/react/navigation.c", "createNativeStackNavigator");
  zx_set(api, "createNativeStackNavigator", v_createNativeStackNavigator);
  zxv_export("createNativeStackNavigator", v_createNativeStackNavigator, "any");
  zxv_export(
      "Library", api,
      "{ _isUndefined(value: any): boolean; _cell(initial: any): any; "
      "NavigationContainer: any; createNativeStackNavigator: any; "
      "_fixture_react_inputs_ts_bind: any; _fixture_react_inputs_ts_mount: any }");
}
