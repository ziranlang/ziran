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
  zx_set(api, "_cell", zx_import("../../state.c", "cell"));
  zxv_export("_cell", zx_get(api, "_cell"));
  Value v_Animated = zx_import("ziran/react/native", "Animated");
  zx_set(api, "Animated", v_Animated);
  zxv_export("Animated", v_Animated);
  Value v_Easing = zx_import("ziran/react/native", "Easing");
  zx_set(api, "Easing", v_Easing);
  zxv_export("Easing", v_Easing);
  Value v_Pressable = zx_import("ziran/react/native", "Pressable");
  zx_set(api, "Pressable", v_Pressable);
  zxv_export("Pressable", v_Pressable);
  Value v_StyleSheet = zx_import("ziran/react/native", "StyleSheet");
  zx_set(api, "StyleSheet", v_StyleSheet);
  zxv_export("StyleSheet", v_StyleSheet);
  Value v_Switch = zx_import("ziran/react/native", "Switch");
  zx_set(api, "Switch", v_Switch);
  zxv_export("Switch", v_Switch);
  Value v_Text = zx_import("ziran/react/native", "Text");
  zx_set(api, "Text", v_Text);
  zxv_export("Text", v_Text);
  Value v_View = zx_import("ziran/react/native", "View");
  zx_set(api, "View", v_View);
  zxv_export("View", v_View);
  zxv_export("Library", api);
}
