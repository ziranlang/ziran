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
  Value v_gdk_event_get_button = zx_import("ziran/gtk3/gdk", "gdk_event_get_button");
  zx_set(api, "gdk_event_get_button", v_gdk_event_get_button);
  zxv_export("gdk_event_get_button", v_gdk_event_get_button);
  Value v_gdk_event_get_click_count =
      zx_import("ziran/gtk3/gdk", "gdk_event_get_click_count");
  zx_set(api, "gdk_event_get_click_count", v_gdk_event_get_click_count);
  zxv_export("gdk_event_get_click_count", v_gdk_event_get_click_count);
  Value v_gdk_event_get_coords = zx_import("ziran/gtk3/gdk", "gdk_event_get_coords");
  zx_set(api, "gdk_event_get_coords", v_gdk_event_get_coords);
  zxv_export("gdk_event_get_coords", v_gdk_event_get_coords);
  Value v_gdk_event_get_event_sequence =
      zx_import("ziran/gtk3/gdk", "gdk_event_get_event_sequence");
  zx_set(api, "gdk_event_get_event_sequence", v_gdk_event_get_event_sequence);
  zxv_export("gdk_event_get_event_sequence", v_gdk_event_get_event_sequence);
  Value v_gdk_event_get_event_type =
      zx_import("ziran/gtk3/gdk", "gdk_event_get_event_type");
  zx_set(api, "gdk_event_get_event_type", v_gdk_event_get_event_type);
  zxv_export("gdk_event_get_event_type", v_gdk_event_get_event_type);
  Value v_gdk_event_get_keycode = zx_import("ziran/gtk3/gdk", "gdk_event_get_keycode");
  zx_set(api, "gdk_event_get_keycode", v_gdk_event_get_keycode);
  zxv_export("gdk_event_get_keycode", v_gdk_event_get_keycode);
  Value v_gdk_event_get_keyval = zx_import("ziran/gtk3/gdk", "gdk_event_get_keyval");
  zx_set(api, "gdk_event_get_keyval", v_gdk_event_get_keyval);
  zxv_export("gdk_event_get_keyval", v_gdk_event_get_keyval);
  Value v_gdk_event_get_root_coords =
      zx_import("ziran/gtk3/gdk", "gdk_event_get_root_coords");
  zx_set(api, "gdk_event_get_root_coords", v_gdk_event_get_root_coords);
  zxv_export("gdk_event_get_root_coords", v_gdk_event_get_root_coords);
  Value v_gdk_event_get_scroll_deltas =
      zx_import("ziran/gtk3/gdk", "gdk_event_get_scroll_deltas");
  zx_set(api, "gdk_event_get_scroll_deltas", v_gdk_event_get_scroll_deltas);
  zxv_export("gdk_event_get_scroll_deltas", v_gdk_event_get_scroll_deltas);
  Value v_gdk_event_get_scroll_direction =
      zx_import("ziran/gtk3/gdk", "gdk_event_get_scroll_direction");
  zx_set(api, "gdk_event_get_scroll_direction", v_gdk_event_get_scroll_direction);
  zxv_export("gdk_event_get_scroll_direction", v_gdk_event_get_scroll_direction);
  Value v_gdk_event_get_state = zx_import("ziran/gtk3/gdk", "gdk_event_get_state");
  zx_set(api, "gdk_event_get_state", v_gdk_event_get_state);
  zxv_export("gdk_event_get_state", v_gdk_event_get_state);
  Value v_gdk_event_get_time = zx_import("ziran/gtk3/gdk", "gdk_event_get_time");
  zx_set(api, "gdk_event_get_time", v_gdk_event_get_time);
  zxv_export("gdk_event_get_time", v_gdk_event_get_time);
  Value v_gdk_event_get_window = zx_import("ziran/gtk3/gdk", "gdk_event_get_window");
  zx_set(api, "gdk_event_get_window", v_gdk_event_get_window);
  zxv_export("gdk_event_get_window", v_gdk_event_get_window);
  Value v_gdk_event_is_scroll_stop_event =
      zx_import("ziran/gtk3/gdk", "gdk_event_is_scroll_stop_event");
  zx_set(api, "gdk_event_is_scroll_stop_event", v_gdk_event_is_scroll_stop_event);
  zxv_export("gdk_event_is_scroll_stop_event", v_gdk_event_is_scroll_stop_event);
  Value v_gdk_events_get_angle = zx_import("ziran/gtk3/gdk", "gdk_events_get_angle");
  zx_set(api, "gdk_events_get_angle", v_gdk_events_get_angle);
  zxv_export("gdk_events_get_angle", v_gdk_events_get_angle);
  Value v_gdk_events_get_center = zx_import("ziran/gtk3/gdk", "gdk_events_get_center");
  zx_set(api, "gdk_events_get_center", v_gdk_events_get_center);
  zxv_export("gdk_events_get_center", v_gdk_events_get_center);
  Value v_gdk_events_get_distance =
      zx_import("ziran/gtk3/gdk", "gdk_events_get_distance");
  zx_set(api, "gdk_events_get_distance", v_gdk_events_get_distance);
  zxv_export("gdk_events_get_distance", v_gdk_events_get_distance);
  Value v_gdk_keyval_convert_case =
      zx_import("ziran/gtk3/gdk", "gdk_keyval_convert_case");
  zx_set(api, "gdk_keyval_convert_case", v_gdk_keyval_convert_case);
  zxv_export("gdk_keyval_convert_case", v_gdk_keyval_convert_case);
  Value v_gdk_keyval_from_name = zx_import("ziran/gtk3/gdk", "gdk_keyval_from_name");
  zx_set(api, "gdk_keyval_from_name", v_gdk_keyval_from_name);
  zxv_export("gdk_keyval_from_name", v_gdk_keyval_from_name);
  Value v_gdk_keyval_is_lower = zx_import("ziran/gtk3/gdk", "gdk_keyval_is_lower");
  zx_set(api, "gdk_keyval_is_lower", v_gdk_keyval_is_lower);
  zxv_export("gdk_keyval_is_lower", v_gdk_keyval_is_lower);
  Value v_gdk_keyval_is_upper = zx_import("ziran/gtk3/gdk", "gdk_keyval_is_upper");
  zx_set(api, "gdk_keyval_is_upper", v_gdk_keyval_is_upper);
  zxv_export("gdk_keyval_is_upper", v_gdk_keyval_is_upper);
  Value v_gdk_keyval_name = zx_import("ziran/gtk3/gdk", "gdk_keyval_name");
  zx_set(api, "gdk_keyval_name", v_gdk_keyval_name);
  zxv_export("gdk_keyval_name", v_gdk_keyval_name);
  Value v_gdk_keyval_to_lower = zx_import("ziran/gtk3/gdk", "gdk_keyval_to_lower");
  zx_set(api, "gdk_keyval_to_lower", v_gdk_keyval_to_lower);
  zxv_export("gdk_keyval_to_lower", v_gdk_keyval_to_lower);
  Value v_gdk_keyval_to_unicode = zx_import("ziran/gtk3/gdk", "gdk_keyval_to_unicode");
  zx_set(api, "gdk_keyval_to_unicode", v_gdk_keyval_to_unicode);
  zxv_export("gdk_keyval_to_unicode", v_gdk_keyval_to_unicode);
  Value v_gdk_keyval_to_upper = zx_import("ziran/gtk3/gdk", "gdk_keyval_to_upper");
  zx_set(api, "gdk_keyval_to_upper", v_gdk_keyval_to_upper);
  zxv_export("gdk_keyval_to_upper", v_gdk_keyval_to_upper);
  Value v_gdk_unicode_to_keyval = zx_import("ziran/gtk3/gdk", "gdk_unicode_to_keyval");
  zx_set(api, "gdk_unicode_to_keyval", v_gdk_unicode_to_keyval);
  zxv_export("gdk_unicode_to_keyval", v_gdk_unicode_to_keyval);
  Value v_gdk_window_constrain_size =
      zx_import("ziran/gtk3/gdk", "gdk_window_constrain_size");
  zx_set(api, "gdk_window_constrain_size", v_gdk_window_constrain_size);
  zxv_export("gdk_window_constrain_size", v_gdk_window_constrain_size);
  zxv_export("Library", api);
}
