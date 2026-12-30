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
  Value v_gdk_atom_intern_static_string =
      zx_import("ziran/gtk3/gdk", "gdk_atom_intern_static_string");
  zx_set(api, "gdk_atom_intern_static_string", v_gdk_atom_intern_static_string);
  zxv_export("gdk_atom_intern_static_string", v_gdk_atom_intern_static_string);
  Value v_gdk_atom_name = zx_import("ziran/gtk3/gdk", "gdk_atom_name");
  zx_set(api, "gdk_atom_name", v_gdk_atom_name);
  zxv_export("gdk_atom_name", v_gdk_atom_name);
  Value v_gdk_display_close = zx_import("ziran/gtk3/gdk", "gdk_display_close");
  zx_set(api, "gdk_display_close", v_gdk_display_close);
  zxv_export("gdk_display_close", v_gdk_display_close);
  Value v_gdk_display_get_default_screen =
      zx_import("ziran/gtk3/gdk", "gdk_display_get_default_screen");
  zx_set(api, "gdk_display_get_default_screen", v_gdk_display_get_default_screen);
  zxv_export("gdk_display_get_default_screen", v_gdk_display_get_default_screen);
  Value v_gdk_display_get_event = zx_import("ziran/gtk3/gdk", "gdk_display_get_event");
  zx_set(api, "gdk_display_get_event", v_gdk_display_get_event);
  zxv_export("gdk_display_get_event", v_gdk_display_get_event);
  Value v_gdk_display_get_monitor =
      zx_import("ziran/gtk3/gdk", "gdk_display_get_monitor");
  zx_set(api, "gdk_display_get_monitor", v_gdk_display_get_monitor);
  zxv_export("gdk_display_get_monitor", v_gdk_display_get_monitor);
  Value v_gdk_display_get_n_monitors =
      zx_import("ziran/gtk3/gdk", "gdk_display_get_n_monitors");
  zx_set(api, "gdk_display_get_n_monitors", v_gdk_display_get_n_monitors);
  zxv_export("gdk_display_get_n_monitors", v_gdk_display_get_n_monitors);
  Value v_gdk_display_has_pending =
      zx_import("ziran/gtk3/gdk", "gdk_display_has_pending");
  zx_set(api, "gdk_display_has_pending", v_gdk_display_has_pending);
  zxv_export("gdk_display_has_pending", v_gdk_display_has_pending);
  Value v_gdk_display_is_closed = zx_import("ziran/gtk3/gdk", "gdk_display_is_closed");
  zx_set(api, "gdk_display_is_closed", v_gdk_display_is_closed);
  zxv_export("gdk_display_is_closed", v_gdk_display_is_closed);
  Value v_gdk_display_open = zx_import("ziran/gtk3/gdk", "gdk_display_open");
  zx_set(api, "gdk_display_open", v_gdk_display_open);
  zxv_export("gdk_display_open", v_gdk_display_open);
  Value v_gdk_display_peek_event =
      zx_import("ziran/gtk3/gdk", "gdk_display_peek_event");
  zx_set(api, "gdk_display_peek_event", v_gdk_display_peek_event);
  zxv_export("gdk_display_peek_event", v_gdk_display_peek_event);
  Value v_gdk_display_put_event = zx_import("ziran/gtk3/gdk", "gdk_display_put_event");
  zx_set(api, "gdk_display_put_event", v_gdk_display_put_event);
  zxv_export("gdk_display_put_event", v_gdk_display_put_event);
  Value v_gdk_event_copy = zx_import("ziran/gtk3/gdk", "gdk_event_copy");
  zx_set(api, "gdk_event_copy", v_gdk_event_copy);
  zxv_export("gdk_event_copy", v_gdk_event_copy);
  Value v_gdk_event_free = zx_import("ziran/gtk3/gdk", "gdk_event_free");
  zx_set(api, "gdk_event_free", v_gdk_event_free);
  zxv_export("gdk_event_free", v_gdk_event_free);
  Value v_gdk_event_get = zx_import("ziran/gtk3/gdk", "gdk_event_get");
  zx_set(api, "gdk_event_get", v_gdk_event_get);
  zxv_export("gdk_event_get", v_gdk_event_get);
  Value v_gdk_event_get_axis = zx_import("ziran/gtk3/gdk", "gdk_event_get_axis");
  zx_set(api, "gdk_event_get_axis", v_gdk_event_get_axis);
  zxv_export("gdk_event_get_axis", v_gdk_event_get_axis);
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
  Value v_gdk_event_get_device = zx_import("ziran/gtk3/gdk", "gdk_event_get_device");
  zx_set(api, "gdk_event_get_device", v_gdk_event_get_device);
  zxv_export("gdk_event_get_device", v_gdk_event_get_device);
  Value v_gdk_event_get_device_tool =
      zx_import("ziran/gtk3/gdk", "gdk_event_get_device_tool");
  zx_set(api, "gdk_event_get_device_tool", v_gdk_event_get_device_tool);
  zxv_export("gdk_event_get_device_tool", v_gdk_event_get_device_tool);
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
  Value v_gdk_event_get_pointer_emulated =
      zx_import("ziran/gtk3/gdk", "gdk_event_get_pointer_emulated");
  zx_set(api, "gdk_event_get_pointer_emulated", v_gdk_event_get_pointer_emulated);
  zxv_export("gdk_event_get_pointer_emulated", v_gdk_event_get_pointer_emulated);
  Value v_gdk_event_get_root_coords =
      zx_import("ziran/gtk3/gdk", "gdk_event_get_root_coords");
  zx_set(api, "gdk_event_get_root_coords", v_gdk_event_get_root_coords);
  zxv_export("gdk_event_get_root_coords", v_gdk_event_get_root_coords);
  Value v_gdk_event_get_scancode =
      zx_import("ziran/gtk3/gdk", "gdk_event_get_scancode");
  zx_set(api, "gdk_event_get_scancode", v_gdk_event_get_scancode);
  zxv_export("gdk_event_get_scancode", v_gdk_event_get_scancode);
  Value v_gdk_event_get_screen = zx_import("ziran/gtk3/gdk", "gdk_event_get_screen");
  zx_set(api, "gdk_event_get_screen", v_gdk_event_get_screen);
  zxv_export("gdk_event_get_screen", v_gdk_event_get_screen);
  Value v_gdk_event_get_scroll_deltas =
      zx_import("ziran/gtk3/gdk", "gdk_event_get_scroll_deltas");
  zx_set(api, "gdk_event_get_scroll_deltas", v_gdk_event_get_scroll_deltas);
  zxv_export("gdk_event_get_scroll_deltas", v_gdk_event_get_scroll_deltas);
  Value v_gdk_event_get_scroll_direction =
      zx_import("ziran/gtk3/gdk", "gdk_event_get_scroll_direction");
  zx_set(api, "gdk_event_get_scroll_direction", v_gdk_event_get_scroll_direction);
  zxv_export("gdk_event_get_scroll_direction", v_gdk_event_get_scroll_direction);
  Value v_gdk_event_get_seat = zx_import("ziran/gtk3/gdk", "gdk_event_get_seat");
  zx_set(api, "gdk_event_get_seat", v_gdk_event_get_seat);
  zxv_export("gdk_event_get_seat", v_gdk_event_get_seat);
  Value v_gdk_event_get_source_device =
      zx_import("ziran/gtk3/gdk", "gdk_event_get_source_device");
  zx_set(api, "gdk_event_get_source_device", v_gdk_event_get_source_device);
  zxv_export("gdk_event_get_source_device", v_gdk_event_get_source_device);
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
  Value v_gdk_event_new = zx_import("ziran/gtk3/gdk", "gdk_event_new");
  zx_set(api, "gdk_event_new", v_gdk_event_new);
  zxv_export("gdk_event_new", v_gdk_event_new);
  Value v_gdk_event_peek = zx_import("ziran/gtk3/gdk", "gdk_event_peek");
  zx_set(api, "gdk_event_peek", v_gdk_event_peek);
  zxv_export("gdk_event_peek", v_gdk_event_peek);
  Value v_gdk_event_put = zx_import("ziran/gtk3/gdk", "gdk_event_put");
  zx_set(api, "gdk_event_put", v_gdk_event_put);
  zxv_export("gdk_event_put", v_gdk_event_put);
  Value v_gdk_event_set_device = zx_import("ziran/gtk3/gdk", "gdk_event_set_device");
  zx_set(api, "gdk_event_set_device", v_gdk_event_set_device);
  zxv_export("gdk_event_set_device", v_gdk_event_set_device);
  Value v_gdk_event_set_device_tool =
      zx_import("ziran/gtk3/gdk", "gdk_event_set_device_tool");
  zx_set(api, "gdk_event_set_device_tool", v_gdk_event_set_device_tool);
  zxv_export("gdk_event_set_device_tool", v_gdk_event_set_device_tool);
  Value v_gdk_event_set_screen = zx_import("ziran/gtk3/gdk", "gdk_event_set_screen");
  zx_set(api, "gdk_event_set_screen", v_gdk_event_set_screen);
  zxv_export("gdk_event_set_screen", v_gdk_event_set_screen);
  Value v_gdk_event_set_source_device =
      zx_import("ziran/gtk3/gdk", "gdk_event_set_source_device");
  zx_set(api, "gdk_event_set_source_device", v_gdk_event_set_source_device);
  zxv_export("gdk_event_set_source_device", v_gdk_event_set_source_device);
  Value v_gdk_event_triggers_context_menu =
      zx_import("ziran/gtk3/gdk", "gdk_event_triggers_context_menu");
  zx_set(api, "gdk_event_triggers_context_menu", v_gdk_event_triggers_context_menu);
  zxv_export("gdk_event_triggers_context_menu", v_gdk_event_triggers_context_menu);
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
  Value v_gdk_events_pending = zx_import("ziran/gtk3/gdk", "gdk_events_pending");
  zx_set(api, "gdk_events_pending", v_gdk_events_pending);
  zxv_export("gdk_events_pending", v_gdk_events_pending);
  Value v_gdk_frame_clock_begin_updating =
      zx_import("ziran/gtk3/gdk", "gdk_frame_clock_begin_updating");
  zx_set(api, "gdk_frame_clock_begin_updating", v_gdk_frame_clock_begin_updating);
  zxv_export("gdk_frame_clock_begin_updating", v_gdk_frame_clock_begin_updating);
  Value v_gdk_frame_clock_end_updating =
      zx_import("ziran/gtk3/gdk", "gdk_frame_clock_end_updating");
  zx_set(api, "gdk_frame_clock_end_updating", v_gdk_frame_clock_end_updating);
  zxv_export("gdk_frame_clock_end_updating", v_gdk_frame_clock_end_updating);
  Value v_gdk_frame_clock_get_current_timings =
      zx_import("ziran/gtk3/gdk", "gdk_frame_clock_get_current_timings");
  zx_set(api, "gdk_frame_clock_get_current_timings",
         v_gdk_frame_clock_get_current_timings);
  zxv_export("gdk_frame_clock_get_current_timings",
             v_gdk_frame_clock_get_current_timings);
  Value v_gdk_frame_clock_get_frame_counter =
      zx_import("ziran/gtk3/gdk", "gdk_frame_clock_get_frame_counter");
  zx_set(api, "gdk_frame_clock_get_frame_counter", v_gdk_frame_clock_get_frame_counter);
  zxv_export("gdk_frame_clock_get_frame_counter", v_gdk_frame_clock_get_frame_counter);
  Value v_gdk_frame_clock_get_history_start =
      zx_import("ziran/gtk3/gdk", "gdk_frame_clock_get_history_start");
  zx_set(api, "gdk_frame_clock_get_history_start", v_gdk_frame_clock_get_history_start);
  zxv_export("gdk_frame_clock_get_history_start", v_gdk_frame_clock_get_history_start);
  Value v_gdk_frame_timings_get_complete =
      zx_import("ziran/gtk3/gdk", "gdk_frame_timings_get_complete");
  zx_set(api, "gdk_frame_timings_get_complete", v_gdk_frame_timings_get_complete);
  zxv_export("gdk_frame_timings_get_complete", v_gdk_frame_timings_get_complete);
  Value v_gdk_frame_timings_get_frame_counter =
      zx_import("ziran/gtk3/gdk", "gdk_frame_timings_get_frame_counter");
  zx_set(api, "gdk_frame_timings_get_frame_counter",
         v_gdk_frame_timings_get_frame_counter);
  zxv_export("gdk_frame_timings_get_frame_counter",
             v_gdk_frame_timings_get_frame_counter);
  Value v_gdk_frame_timings_get_frame_time =
      zx_import("ziran/gtk3/gdk", "gdk_frame_timings_get_frame_time");
  zx_set(api, "gdk_frame_timings_get_frame_time", v_gdk_frame_timings_get_frame_time);
  zxv_export("gdk_frame_timings_get_frame_time", v_gdk_frame_timings_get_frame_time);
  Value v_gdk_frame_timings_get_presentation_time =
      zx_import("ziran/gtk3/gdk", "gdk_frame_timings_get_presentation_time");
  zx_set(api, "gdk_frame_timings_get_presentation_time",
         v_gdk_frame_timings_get_presentation_time);
  zxv_export("gdk_frame_timings_get_presentation_time",
             v_gdk_frame_timings_get_presentation_time);
  Value v_gdk_frame_timings_get_refresh_interval =
      zx_import("ziran/gtk3/gdk", "gdk_frame_timings_get_refresh_interval");
  zx_set(api, "gdk_frame_timings_get_refresh_interval",
         v_gdk_frame_timings_get_refresh_interval);
  zxv_export("gdk_frame_timings_get_refresh_interval",
             v_gdk_frame_timings_get_refresh_interval);
  Value v_gdk_frame_timings_ref = zx_import("ziran/gtk3/gdk", "gdk_frame_timings_ref");
  zx_set(api, "gdk_frame_timings_ref", v_gdk_frame_timings_ref);
  zxv_export("gdk_frame_timings_ref", v_gdk_frame_timings_ref);
  Value v_gdk_frame_timings_unref =
      zx_import("ziran/gtk3/gdk", "gdk_frame_timings_unref");
  zx_set(api, "gdk_frame_timings_unref", v_gdk_frame_timings_unref);
  zxv_export("gdk_frame_timings_unref", v_gdk_frame_timings_unref);
  Value v_gdk_get_program_class = zx_import("ziran/gtk3/gdk", "gdk_get_program_class");
  zx_set(api, "gdk_get_program_class", v_gdk_get_program_class);
  zxv_export("gdk_get_program_class", v_gdk_get_program_class);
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
  Value v_gdk_monitor_get_geometry =
      zx_import("ziran/gtk3/gdk", "gdk_monitor_get_geometry");
  zx_set(api, "gdk_monitor_get_geometry", v_gdk_monitor_get_geometry);
  zxv_export("gdk_monitor_get_geometry", v_gdk_monitor_get_geometry);
  Value v_gdk_monitor_get_scale_factor =
      zx_import("ziran/gtk3/gdk", "gdk_monitor_get_scale_factor");
  zx_set(api, "gdk_monitor_get_scale_factor", v_gdk_monitor_get_scale_factor);
  zxv_export("gdk_monitor_get_scale_factor", v_gdk_monitor_get_scale_factor);
  Value v_gdk_rgba_copy = zx_import("ziran/gtk3/gdk", "gdk_rgba_copy");
  zx_set(api, "gdk_rgba_copy", v_gdk_rgba_copy);
  zxv_export("gdk_rgba_copy", v_gdk_rgba_copy);
  Value v_gdk_rgba_equal = zx_import("ziran/gtk3/gdk", "gdk_rgba_equal");
  zx_set(api, "gdk_rgba_equal", v_gdk_rgba_equal);
  zxv_export("gdk_rgba_equal", v_gdk_rgba_equal);
  Value v_gdk_rgba_parse = zx_import("ziran/gtk3/gdk", "gdk_rgba_parse");
  zx_set(api, "gdk_rgba_parse", v_gdk_rgba_parse);
  zxv_export("gdk_rgba_parse", v_gdk_rgba_parse);
  Value v_gdk_rgba_to_string = zx_import("ziran/gtk3/gdk", "gdk_rgba_to_string");
  zx_set(api, "gdk_rgba_to_string", v_gdk_rgba_to_string);
  zxv_export("gdk_rgba_to_string", v_gdk_rgba_to_string);
  Value v_gdk_screen_get_height = zx_import("ziran/gtk3/gdk", "gdk_screen_get_height");
  zx_set(api, "gdk_screen_get_height", v_gdk_screen_get_height);
  zxv_export("gdk_screen_get_height", v_gdk_screen_get_height);
  Value v_gdk_screen_get_root_window =
      zx_import("ziran/gtk3/gdk", "gdk_screen_get_root_window");
  zx_set(api, "gdk_screen_get_root_window", v_gdk_screen_get_root_window);
  zxv_export("gdk_screen_get_root_window", v_gdk_screen_get_root_window);
  Value v_gdk_screen_get_width = zx_import("ziran/gtk3/gdk", "gdk_screen_get_width");
  zx_set(api, "gdk_screen_get_width", v_gdk_screen_get_width);
  zxv_export("gdk_screen_get_width", v_gdk_screen_get_width);
  Value v_gdk_set_program_class = zx_import("ziran/gtk3/gdk", "gdk_set_program_class");
  zx_set(api, "gdk_set_program_class", v_gdk_set_program_class);
  zxv_export("gdk_set_program_class", v_gdk_set_program_class);
  Value v_gdk_unicode_to_keyval = zx_import("ziran/gtk3/gdk", "gdk_unicode_to_keyval");
  zx_set(api, "gdk_unicode_to_keyval", v_gdk_unicode_to_keyval);
  zxv_export("gdk_unicode_to_keyval", v_gdk_unicode_to_keyval);
  Value v_gdk_window_constrain_size =
      zx_import("ziran/gtk3/gdk", "gdk_window_constrain_size");
  zx_set(api, "gdk_window_constrain_size", v_gdk_window_constrain_size);
  zxv_export("gdk_window_constrain_size", v_gdk_window_constrain_size);
  Value v_gdk_window_destroy = zx_import("ziran/gtk3/gdk", "gdk_window_destroy");
  zx_set(api, "gdk_window_destroy", v_gdk_window_destroy);
  zxv_export("gdk_window_destroy", v_gdk_window_destroy);
  Value v_gdk_window_get_frame_clock =
      zx_import("ziran/gtk3/gdk", "gdk_window_get_frame_clock");
  zx_set(api, "gdk_window_get_frame_clock", v_gdk_window_get_frame_clock);
  zxv_export("gdk_window_get_frame_clock", v_gdk_window_get_frame_clock);
  Value v_gdk_window_get_height = zx_import("ziran/gtk3/gdk", "gdk_window_get_height");
  zx_set(api, "gdk_window_get_height", v_gdk_window_get_height);
  zxv_export("gdk_window_get_height", v_gdk_window_get_height);
  Value v_gdk_window_get_width = zx_import("ziran/gtk3/gdk", "gdk_window_get_width");
  zx_set(api, "gdk_window_get_width", v_gdk_window_get_width);
  zxv_export("gdk_window_get_width", v_gdk_window_get_width);
  Value v_gdk_window_hide = zx_import("ziran/gtk3/gdk", "gdk_window_hide");
  zx_set(api, "gdk_window_hide", v_gdk_window_hide);
  zxv_export("gdk_window_hide", v_gdk_window_hide);
  Value v_gdk_window_is_destroyed =
      zx_import("ziran/gtk3/gdk", "gdk_window_is_destroyed");
  zx_set(api, "gdk_window_is_destroyed", v_gdk_window_is_destroyed);
  zxv_export("gdk_window_is_destroyed", v_gdk_window_is_destroyed);
  Value v_gdk_window_is_visible = zx_import("ziran/gtk3/gdk", "gdk_window_is_visible");
  zx_set(api, "gdk_window_is_visible", v_gdk_window_is_visible);
  zxv_export("gdk_window_is_visible", v_gdk_window_is_visible);
  Value v_gdk_window_new = zx_import("ziran/gtk3/gdk", "gdk_window_new");
  zx_set(api, "gdk_window_new", v_gdk_window_new);
  zxv_export("gdk_window_new", v_gdk_window_new);
  Value v_gdk_window_resize = zx_import("ziran/gtk3/gdk", "gdk_window_resize");
  zx_set(api, "gdk_window_resize", v_gdk_window_resize);
  zxv_export("gdk_window_resize", v_gdk_window_resize);
  Value v_gdk_window_show = zx_import("ziran/gtk3/gdk", "gdk_window_show");
  zx_set(api, "gdk_window_show", v_gdk_window_show);
  zxv_export("gdk_window_show", v_gdk_window_show);
  Value v_gtk3_frame_feedback = zx_import("ziran/gtk3/gdk", "gtk3_frame_feedback");
  zx_set(api, "gtk3_frame_feedback", v_gtk3_frame_feedback);
  zxv_export("gtk3_frame_feedback", v_gtk3_frame_feedback);
  Value v_gtk3_frame_tick = zx_import("ziran/gtk3/gdk", "gtk3_frame_tick");
  zx_set(api, "gtk3_frame_tick", v_gtk3_frame_tick);
  zxv_export("gtk3_frame_tick", v_gtk3_frame_tick);
  zxv_export("Library", api);
}
