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
  Value v_gtk3_append_row = zx_import("ziran/gtk3/view", "gtk3_append_row");
  zx_set(api, "gtk3_append_row", v_gtk3_append_row);
  zxv_export("gtk3_append_row", v_gtk3_append_row);
  Value v_gtk3_cell_intersects = zx_import("ziran/gtk3/view", "gtk3_cell_intersects");
  zx_set(api, "gtk3_cell_intersects", v_gtk3_cell_intersects);
  zxv_export("gtk3_cell_intersects", v_gtk3_cell_intersects);
  Value v_gtk3_clear_rows = zx_import("ziran/gtk3/view", "gtk3_clear_rows");
  zx_set(api, "gtk3_clear_rows", v_gtk3_clear_rows);
  zxv_export("gtk3_clear_rows", v_gtk3_clear_rows);
  Value v_gtk3_rectangle = zx_import("ziran/gtk3/view", "gtk3_rectangle");
  zx_set(api, "gtk3_rectangle", v_gtk3_rectangle);
  zxv_export("gtk3_rectangle", v_gtk3_rectangle);
  Value v_gtk3_rubberband_begin = zx_import("ziran/gtk3/view", "gtk3_rubberband_begin");
  zx_set(api, "gtk3_rubberband_begin", v_gtk3_rubberband_begin);
  zxv_export("gtk3_rubberband_begin", v_gtk3_rubberband_begin);
  Value v_gtk3_rubberband_end = zx_import("ziran/gtk3/view", "gtk3_rubberband_end");
  zx_set(api, "gtk3_rubberband_end", v_gtk3_rubberband_end);
  zxv_export("gtk3_rubberband_end", v_gtk3_rubberband_end);
  Value v_gtk3_rubberband_update =
      zx_import("ziran/gtk3/view", "gtk3_rubberband_update");
  zx_set(api, "gtk3_rubberband_update", v_gtk3_rubberband_update);
  zxv_export("gtk3_rubberband_update", v_gtk3_rubberband_update);
  Value v_gtk3_set_scroll_offsets =
      zx_import("ziran/gtk3/view", "gtk3_set_scroll_offsets");
  zx_set(api, "gtk3_set_scroll_offsets", v_gtk3_set_scroll_offsets);
  zxv_export("gtk3_set_scroll_offsets", v_gtk3_set_scroll_offsets);
  Value v_gtk_adjustment_clamp_page =
      zx_import("ziran/gtk3/view", "gtk_adjustment_clamp_page");
  zx_set(api, "gtk_adjustment_clamp_page", v_gtk_adjustment_clamp_page);
  zxv_export("gtk_adjustment_clamp_page", v_gtk_adjustment_clamp_page);
  Value v_gtk_adjustment_get_value =
      zx_import("ziran/gtk3/view", "gtk_adjustment_get_value");
  zx_set(api, "gtk_adjustment_get_value", v_gtk_adjustment_get_value);
  zxv_export("gtk_adjustment_get_value", v_gtk_adjustment_get_value);
  Value v_gtk_adjustment_new = zx_import("ziran/gtk3/view", "gtk_adjustment_new");
  zx_set(api, "gtk_adjustment_new", v_gtk_adjustment_new);
  zxv_export("gtk_adjustment_new", v_gtk_adjustment_new);
  Value v_gtk_box_new = zx_import("ziran/gtk3/view", "gtk_box_new");
  zx_set(api, "gtk_box_new", v_gtk_box_new);
  zxv_export("gtk_box_new", v_gtk_box_new);
  Value v_gtk_container_add = zx_import("ziran/gtk3/view", "gtk_container_add");
  zx_set(api, "gtk_container_add", v_gtk_container_add);
  zxv_export("gtk_container_add", v_gtk_container_add);
  Value v_gtk_container_remove = zx_import("ziran/gtk3/view", "gtk_container_remove");
  zx_set(api, "gtk_container_remove", v_gtk_container_remove);
  zxv_export("gtk_container_remove", v_gtk_container_remove);
  Value v_gtk_icon_view_convert_widget_to_bin_window_coords =
      zx_import("ziran/gtk3/view", "gtk_icon_view_convert_widget_to_bin_window_coords");
  zx_set(api, "gtk_icon_view_convert_widget_to_bin_window_coords",
         v_gtk_icon_view_convert_widget_to_bin_window_coords);
  zxv_export("gtk_icon_view_convert_widget_to_bin_window_coords",
             v_gtk_icon_view_convert_widget_to_bin_window_coords);
  Value v_gtk_icon_view_get_cell_rect =
      zx_import("ziran/gtk3/view", "gtk_icon_view_get_cell_rect");
  zx_set(api, "gtk_icon_view_get_cell_rect", v_gtk_icon_view_get_cell_rect);
  zxv_export("gtk_icon_view_get_cell_rect", v_gtk_icon_view_get_cell_rect);
  Value v_gtk_icon_view_get_item_at_pos =
      zx_import("ziran/gtk3/view", "gtk_icon_view_get_item_at_pos");
  zx_set(api, "gtk_icon_view_get_item_at_pos", v_gtk_icon_view_get_item_at_pos);
  zxv_export("gtk_icon_view_get_item_at_pos", v_gtk_icon_view_get_item_at_pos);
  Value v_gtk_icon_view_new = zx_import("ziran/gtk3/view", "gtk_icon_view_new");
  zx_set(api, "gtk_icon_view_new", v_gtk_icon_view_new);
  zxv_export("gtk_icon_view_new", v_gtk_icon_view_new);
  Value v_gtk_icon_view_path_is_selected =
      zx_import("ziran/gtk3/view", "gtk_icon_view_path_is_selected");
  zx_set(api, "gtk_icon_view_path_is_selected", v_gtk_icon_view_path_is_selected);
  zxv_export("gtk_icon_view_path_is_selected", v_gtk_icon_view_path_is_selected);
  Value v_gtk_icon_view_select_path =
      zx_import("ziran/gtk3/view", "gtk_icon_view_select_path");
  zx_set(api, "gtk_icon_view_select_path", v_gtk_icon_view_select_path);
  zxv_export("gtk_icon_view_select_path", v_gtk_icon_view_select_path);
  Value v_gtk_icon_view_set_selection_mode =
      zx_import("ziran/gtk3/view", "gtk_icon_view_set_selection_mode");
  zx_set(api, "gtk_icon_view_set_selection_mode", v_gtk_icon_view_set_selection_mode);
  zxv_export("gtk_icon_view_set_selection_mode", v_gtk_icon_view_set_selection_mode);
  Value v_gtk_label_get_text = zx_import("ziran/gtk3/view", "gtk_label_get_text");
  zx_set(api, "gtk_label_get_text", v_gtk_label_get_text);
  zxv_export("gtk_label_get_text", v_gtk_label_get_text);
  Value v_gtk_label_new = zx_import("ziran/gtk3/view", "gtk_label_new");
  zx_set(api, "gtk_label_new", v_gtk_label_new);
  zxv_export("gtk_label_new", v_gtk_label_new);
  Value v_gtk_tree_selection_count_selected_rows =
      zx_import("ziran/gtk3/view", "gtk_tree_selection_count_selected_rows");
  zx_set(api, "gtk_tree_selection_count_selected_rows",
         v_gtk_tree_selection_count_selected_rows);
  zxv_export("gtk_tree_selection_count_selected_rows",
             v_gtk_tree_selection_count_selected_rows);
  Value v_gtk_tree_selection_select_range =
      zx_import("ziran/gtk3/view", "gtk_tree_selection_select_range");
  zx_set(api, "gtk_tree_selection_select_range", v_gtk_tree_selection_select_range);
  zxv_export("gtk_tree_selection_select_range", v_gtk_tree_selection_select_range);
  Value v_gtk_tree_selection_set_mode =
      zx_import("ziran/gtk3/view", "gtk_tree_selection_set_mode");
  zx_set(api, "gtk_tree_selection_set_mode", v_gtk_tree_selection_set_mode);
  zxv_export("gtk_tree_selection_set_mode", v_gtk_tree_selection_set_mode);
  Value v_gtk_tree_selection_unselect_range =
      zx_import("ziran/gtk3/view", "gtk_tree_selection_unselect_range");
  zx_set(api, "gtk_tree_selection_unselect_range", v_gtk_tree_selection_unselect_range);
  zxv_export("gtk_tree_selection_unselect_range", v_gtk_tree_selection_unselect_range);
  Value v_gtk_tree_view_get_selection =
      zx_import("ziran/gtk3/view", "gtk_tree_view_get_selection");
  zx_set(api, "gtk_tree_view_get_selection", v_gtk_tree_view_get_selection);
  zxv_export("gtk_tree_view_get_selection", v_gtk_tree_view_get_selection);
  Value v_gtk_tree_view_new = zx_import("ziran/gtk3/view", "gtk_tree_view_new");
  zx_set(api, "gtk_tree_view_new", v_gtk_tree_view_new);
  zxv_export("gtk_tree_view_new", v_gtk_tree_view_new);
  Value v_gtk_widget_is_sensitive =
      zx_import("ziran/gtk3/view", "gtk_widget_is_sensitive");
  zx_set(api, "gtk_widget_is_sensitive", v_gtk_widget_is_sensitive);
  zxv_export("gtk_widget_is_sensitive", v_gtk_widget_is_sensitive);
  Value v_gtk_widget_is_visible = zx_import("ziran/gtk3/view", "gtk_widget_is_visible");
  zx_set(api, "gtk_widget_is_visible", v_gtk_widget_is_visible);
  zxv_export("gtk_widget_is_visible", v_gtk_widget_is_visible);
  Value v_gtk_widget_set_sensitive =
      zx_import("ziran/gtk3/view", "gtk_widget_set_sensitive");
  zx_set(api, "gtk_widget_set_sensitive", v_gtk_widget_set_sensitive);
  zxv_export("gtk_widget_set_sensitive", v_gtk_widget_set_sensitive);
  Value v_gtk_widget_show_all = zx_import("ziran/gtk3/view", "gtk_widget_show_all");
  zx_set(api, "gtk_widget_show_all", v_gtk_widget_show_all);
  zxv_export("gtk_widget_show_all", v_gtk_widget_show_all);
  zxv_export("Library", api);
}
