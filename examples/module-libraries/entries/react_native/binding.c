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
  zx_set(api, "_cell", zx_import("../../state.c", "cell"));
  zxv_export("_cell", zx_get(api, "_cell"), "(initial: any) => any");
  Value v_Animated = zx_import("../../../../modules/react/native.c", "Animated");
  zx_set(api, "Animated", v_Animated);
  zxv_export("Animated", v_Animated, "any");
  Value v_Easing = zx_import("../../../../modules/react/native.c", "Easing");
  zx_set(api, "Easing", v_Easing);
  zxv_export("Easing", v_Easing, "any");
  Value v_StyleSheet = zx_import("../../../../modules/react/native.c", "StyleSheet");
  zx_set(api, "StyleSheet", v_StyleSheet);
  zxv_export("StyleSheet", v_StyleSheet, "any");
  Value v_Text = zx_import("../../../../modules/react/native.c", "Text");
  zx_set(api, "Text", v_Text);
  zxv_export("Text", v_Text, "any");
  zxv_export("Library", api,
             "{ _isUndefined(value: any): boolean; _cell(initial: any): any; Animated: "
             "any; Easing: any; StyleSheet: any; Text: any }");
}
