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
  Value v_atk_object_get_name = zx_import("ziran/gtk3/view", "atk_object_get_name");
  zx_set(api, "atk_object_get_name", v_atk_object_get_name);
  zxv_export("atk_object_get_name", v_atk_object_get_name);
  Value v_atk_object_ref_relation_set =
      zx_import("ziran/gtk3/view", "atk_object_ref_relation_set");
  zx_set(api, "atk_object_ref_relation_set", v_atk_object_ref_relation_set);
  zxv_export("atk_object_ref_relation_set", v_atk_object_ref_relation_set);
  Value v_atk_relation_get_target =
      zx_import("ziran/gtk3/view", "atk_relation_get_target");
  zx_set(api, "atk_relation_get_target", v_atk_relation_get_target);
  zxv_export("atk_relation_get_target", v_atk_relation_get_target);
  Value v_atk_relation_new = zx_import("ziran/gtk3/view", "atk_relation_new");
  zx_set(api, "atk_relation_new", v_atk_relation_new);
  zxv_export("atk_relation_new", v_atk_relation_new);
  Value v_atk_relation_set_add = zx_import("ziran/gtk3/view", "atk_relation_set_add");
  zx_set(api, "atk_relation_set_add", v_atk_relation_set_add);
  zxv_export("atk_relation_set_add", v_atk_relation_set_add);
  Value v_atk_relation_set_get_relation_by_type =
      zx_import("ziran/gtk3/view", "atk_relation_set_get_relation_by_type");
  zx_set(api, "atk_relation_set_get_relation_by_type",
         v_atk_relation_set_get_relation_by_type);
  zxv_export("atk_relation_set_get_relation_by_type",
             v_atk_relation_set_get_relation_by_type);
  Value v_g_signal_connect = zx_import("ziran/gtk3/view", "g_signal_connect");
  zx_set(api, "g_signal_connect", v_g_signal_connect);
  zxv_export("g_signal_connect", v_g_signal_connect);
  Value v_g_signal_handler_disconnect =
      zx_import("ziran/gtk3/view", "g_signal_handler_disconnect");
  zx_set(api, "g_signal_handler_disconnect", v_g_signal_handler_disconnect);
  zxv_export("g_signal_handler_disconnect", v_g_signal_handler_disconnect);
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
  Value v_gtk3_render_widget = zx_import("ziran/gtk3/view", "gtk3_render_widget");
  zx_set(api, "gtk3_render_widget", v_gtk3_render_widget);
  zxv_export("gtk3_render_widget", v_gtk3_render_widget);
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
  Value v_gtk_box_pack_start = zx_import("ziran/gtk3/view", "gtk_box_pack_start");
  zx_set(api, "gtk_box_pack_start", v_gtk_box_pack_start);
  zxv_export("gtk_box_pack_start", v_gtk_box_pack_start);
  Value v_gtk_button_clicked = zx_import("ziran/gtk3/view", "gtk_button_clicked");
  zx_set(api, "gtk_button_clicked", v_gtk_button_clicked);
  zxv_export("gtk_button_clicked", v_gtk_button_clicked);
  Value v_gtk_button_new = zx_import("ziran/gtk3/view", "gtk_button_new");
  zx_set(api, "gtk_button_new", v_gtk_button_new);
  zxv_export("gtk_button_new", v_gtk_button_new);
  Value v_gtk_container_add = zx_import("ziran/gtk3/view", "gtk_container_add");
  zx_set(api, "gtk_container_add", v_gtk_container_add);
  zxv_export("gtk_container_add", v_gtk_container_add);
  Value v_gtk_container_remove = zx_import("ziran/gtk3/view", "gtk_container_remove");
  zx_set(api, "gtk_container_remove", v_gtk_container_remove);
  zxv_export("gtk_container_remove", v_gtk_container_remove);
  Value v_gtk_drawing_area_new = zx_import("ziran/gtk3/view", "gtk_drawing_area_new");
  zx_set(api, "gtk_drawing_area_new", v_gtk_drawing_area_new);
  zxv_export("gtk_drawing_area_new", v_gtk_drawing_area_new);
  Value v_gtk_entry_new = zx_import("ziran/gtk3/view", "gtk_entry_new");
  zx_set(api, "gtk_entry_new", v_gtk_entry_new);
  zxv_export("gtk_entry_new", v_gtk_entry_new);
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
  Value v_gtk_icon_view_get_visible_range =
      zx_import("ziran/gtk3/view", "gtk_icon_view_get_visible_range");
  zx_set(api, "gtk_icon_view_get_visible_range", v_gtk_icon_view_get_visible_range);
  zxv_export("gtk_icon_view_get_visible_range", v_gtk_icon_view_get_visible_range);
  Value v_gtk_icon_view_new = zx_import("ziran/gtk3/view", "gtk_icon_view_new");
  zx_set(api, "gtk_icon_view_new", v_gtk_icon_view_new);
  zxv_export("gtk_icon_view_new", v_gtk_icon_view_new);
  Value v_gtk_icon_view_new_with_model =
      zx_import("ziran/gtk3/view", "gtk_icon_view_new_with_model");
  zx_set(api, "gtk_icon_view_new_with_model", v_gtk_icon_view_new_with_model);
  zxv_export("gtk_icon_view_new_with_model", v_gtk_icon_view_new_with_model);
  Value v_gtk_icon_view_path_is_selected =
      zx_import("ziran/gtk3/view", "gtk_icon_view_path_is_selected");
  zx_set(api, "gtk_icon_view_path_is_selected", v_gtk_icon_view_path_is_selected);
  zxv_export("gtk_icon_view_path_is_selected", v_gtk_icon_view_path_is_selected);
  Value v_gtk_icon_view_scroll_to_path =
      zx_import("ziran/gtk3/view", "gtk_icon_view_scroll_to_path");
  zx_set(api, "gtk_icon_view_scroll_to_path", v_gtk_icon_view_scroll_to_path);
  zxv_export("gtk_icon_view_scroll_to_path", v_gtk_icon_view_scroll_to_path);
  Value v_gtk_icon_view_select_path =
      zx_import("ziran/gtk3/view", "gtk_icon_view_select_path");
  zx_set(api, "gtk_icon_view_select_path", v_gtk_icon_view_select_path);
  zxv_export("gtk_icon_view_select_path", v_gtk_icon_view_select_path);
  Value v_gtk_icon_view_set_selection_mode =
      zx_import("ziran/gtk3/view", "gtk_icon_view_set_selection_mode");
  zx_set(api, "gtk_icon_view_set_selection_mode", v_gtk_icon_view_set_selection_mode);
  zxv_export("gtk_icon_view_set_selection_mode", v_gtk_icon_view_set_selection_mode);
  Value v_gtk_icon_view_set_text_column =
      zx_import("ziran/gtk3/view", "gtk_icon_view_set_text_column");
  zx_set(api, "gtk_icon_view_set_text_column", v_gtk_icon_view_set_text_column);
  zxv_export("gtk_icon_view_set_text_column", v_gtk_icon_view_set_text_column);
  Value v_gtk_label_get_text = zx_import("ziran/gtk3/view", "gtk_label_get_text");
  zx_set(api, "gtk_label_get_text", v_gtk_label_get_text);
  zxv_export("gtk_label_get_text", v_gtk_label_get_text);
  Value v_gtk_label_new = zx_import("ziran/gtk3/view", "gtk_label_new");
  zx_set(api, "gtk_label_new", v_gtk_label_new);
  zxv_export("gtk_label_new", v_gtk_label_new);
  Value v_gtk_list_store_append = zx_import("ziran/gtk3/view", "gtk_list_store_append");
  zx_set(api, "gtk_list_store_append", v_gtk_list_store_append);
  zxv_export("gtk_list_store_append", v_gtk_list_store_append);
  Value v_gtk_list_store_newv = zx_import("ziran/gtk3/view", "gtk_list_store_newv");
  zx_set(api, "gtk_list_store_newv", v_gtk_list_store_newv);
  zxv_export("gtk_list_store_newv", v_gtk_list_store_newv);
  Value v_gtk_list_store_prepend =
      zx_import("ziran/gtk3/view", "gtk_list_store_prepend");
  zx_set(api, "gtk_list_store_prepend", v_gtk_list_store_prepend);
  zxv_export("gtk_list_store_prepend", v_gtk_list_store_prepend);
  Value v_gtk_list_store_remove = zx_import("ziran/gtk3/view", "gtk_list_store_remove");
  zx_set(api, "gtk_list_store_remove", v_gtk_list_store_remove);
  zxv_export("gtk_list_store_remove", v_gtk_list_store_remove);
  Value v_gtk_list_store_set_value =
      zx_import("ziran/gtk3/view", "gtk_list_store_set_value");
  zx_set(api, "gtk_list_store_set_value", v_gtk_list_store_set_value);
  zxv_export("gtk_list_store_set_value", v_gtk_list_store_set_value);
  Value v_gtk_list_store_swap = zx_import("ziran/gtk3/view", "gtk_list_store_swap");
  zx_set(api, "gtk_list_store_swap", v_gtk_list_store_swap);
  zxv_export("gtk_list_store_swap", v_gtk_list_store_swap);
  Value v_gtk_tree_model_get_string_from_iter =
      zx_import("ziran/gtk3/view", "gtk_tree_model_get_string_from_iter");
  zx_set(api, "gtk_tree_model_get_string_from_iter",
         v_gtk_tree_model_get_string_from_iter);
  zxv_export("gtk_tree_model_get_string_from_iter",
             v_gtk_tree_model_get_string_from_iter);
  Value v_gtk_tree_model_get_value =
      zx_import("ziran/gtk3/view", "gtk_tree_model_get_value");
  zx_set(api, "gtk_tree_model_get_value", v_gtk_tree_model_get_value);
  zxv_export("gtk_tree_model_get_value", v_gtk_tree_model_get_value);
  Value v_gtk_tree_model_iter_n_children =
      zx_import("ziran/gtk3/view", "gtk_tree_model_iter_n_children");
  zx_set(api, "gtk_tree_model_iter_n_children", v_gtk_tree_model_iter_n_children);
  zxv_export("gtk_tree_model_iter_n_children", v_gtk_tree_model_iter_n_children);
  Value v_gtk_tree_path_new_first =
      zx_import("ziran/gtk3/view", "gtk_tree_path_new_first");
  zx_set(api, "gtk_tree_path_new_first", v_gtk_tree_path_new_first);
  zxv_export("gtk_tree_path_new_first", v_gtk_tree_path_new_first);
  Value v_gtk_tree_path_new_from_string =
      zx_import("ziran/gtk3/view", "gtk_tree_path_new_from_string");
  zx_set(api, "gtk_tree_path_new_from_string", v_gtk_tree_path_new_from_string);
  zxv_export("gtk_tree_path_new_from_string", v_gtk_tree_path_new_from_string);
  Value v_gtk_tree_path_to_string =
      zx_import("ziran/gtk3/view", "gtk_tree_path_to_string");
  zx_set(api, "gtk_tree_path_to_string", v_gtk_tree_path_to_string);
  zxv_export("gtk_tree_path_to_string", v_gtk_tree_path_to_string);
  Value v_gtk_tree_path_up = zx_import("ziran/gtk3/view", "gtk_tree_path_up");
  zx_set(api, "gtk_tree_path_up", v_gtk_tree_path_up);
  zxv_export("gtk_tree_path_up", v_gtk_tree_path_up);
  Value v_gtk_tree_row_reference_get_path =
      zx_import("ziran/gtk3/view", "gtk_tree_row_reference_get_path");
  zx_set(api, "gtk_tree_row_reference_get_path", v_gtk_tree_row_reference_get_path);
  zxv_export("gtk_tree_row_reference_get_path", v_gtk_tree_row_reference_get_path);
  Value v_gtk_tree_row_reference_new =
      zx_import("ziran/gtk3/view", "gtk_tree_row_reference_new");
  zx_set(api, "gtk_tree_row_reference_new", v_gtk_tree_row_reference_new);
  zxv_export("gtk_tree_row_reference_new", v_gtk_tree_row_reference_new);
  Value v_gtk_tree_row_reference_valid =
      zx_import("ziran/gtk3/view", "gtk_tree_row_reference_valid");
  zx_set(api, "gtk_tree_row_reference_valid", v_gtk_tree_row_reference_valid);
  zxv_export("gtk_tree_row_reference_valid", v_gtk_tree_row_reference_valid);
  Value v_gtk_tree_selection_count_selected_rows =
      zx_import("ziran/gtk3/view", "gtk_tree_selection_count_selected_rows");
  zx_set(api, "gtk_tree_selection_count_selected_rows",
         v_gtk_tree_selection_count_selected_rows);
  zxv_export("gtk_tree_selection_count_selected_rows",
             v_gtk_tree_selection_count_selected_rows);
  Value v_gtk_tree_selection_path_is_selected =
      zx_import("ziran/gtk3/view", "gtk_tree_selection_path_is_selected");
  zx_set(api, "gtk_tree_selection_path_is_selected",
         v_gtk_tree_selection_path_is_selected);
  zxv_export("gtk_tree_selection_path_is_selected",
             v_gtk_tree_selection_path_is_selected);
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
  Value v_gtk_tree_sortable_get_sort_column_id =
      zx_import("ziran/gtk3/view", "gtk_tree_sortable_get_sort_column_id");
  zx_set(api, "gtk_tree_sortable_get_sort_column_id",
         v_gtk_tree_sortable_get_sort_column_id);
  zxv_export("gtk_tree_sortable_get_sort_column_id",
             v_gtk_tree_sortable_get_sort_column_id);
  Value v_gtk_tree_sortable_set_sort_column_id =
      zx_import("ziran/gtk3/view", "gtk_tree_sortable_set_sort_column_id");
  zx_set(api, "gtk_tree_sortable_set_sort_column_id",
         v_gtk_tree_sortable_set_sort_column_id);
  zxv_export("gtk_tree_sortable_set_sort_column_id",
             v_gtk_tree_sortable_set_sort_column_id);
  Value v_gtk_tree_view_append_column =
      zx_import("ziran/gtk3/view", "gtk_tree_view_append_column");
  zx_set(api, "gtk_tree_view_append_column", v_gtk_tree_view_append_column);
  zxv_export("gtk_tree_view_append_column", v_gtk_tree_view_append_column);
  Value v_gtk_tree_view_column_get_title =
      zx_import("ziran/gtk3/view", "gtk_tree_view_column_get_title");
  zx_set(api, "gtk_tree_view_column_get_title", v_gtk_tree_view_column_get_title);
  zxv_export("gtk_tree_view_column_get_title", v_gtk_tree_view_column_get_title);
  Value v_gtk_tree_view_column_new =
      zx_import("ziran/gtk3/view", "gtk_tree_view_column_new");
  zx_set(api, "gtk_tree_view_column_new", v_gtk_tree_view_column_new);
  zxv_export("gtk_tree_view_column_new", v_gtk_tree_view_column_new);
  Value v_gtk_tree_view_column_set_title =
      zx_import("ziran/gtk3/view", "gtk_tree_view_column_set_title");
  zx_set(api, "gtk_tree_view_column_set_title", v_gtk_tree_view_column_set_title);
  zxv_export("gtk_tree_view_column_set_title", v_gtk_tree_view_column_set_title);
  Value v_gtk_tree_view_get_column =
      zx_import("ziran/gtk3/view", "gtk_tree_view_get_column");
  zx_set(api, "gtk_tree_view_get_column", v_gtk_tree_view_get_column);
  zxv_export("gtk_tree_view_get_column", v_gtk_tree_view_get_column);
  Value v_gtk_tree_view_get_cursor =
      zx_import("ziran/gtk3/view", "gtk_tree_view_get_cursor");
  zx_set(api, "gtk_tree_view_get_cursor", v_gtk_tree_view_get_cursor);
  zxv_export("gtk_tree_view_get_cursor", v_gtk_tree_view_get_cursor);
  Value v_gtk_tree_view_get_selection =
      zx_import("ziran/gtk3/view", "gtk_tree_view_get_selection");
  zx_set(api, "gtk_tree_view_get_selection", v_gtk_tree_view_get_selection);
  zxv_export("gtk_tree_view_get_selection", v_gtk_tree_view_get_selection);
  Value v_gtk_tree_view_new = zx_import("ziran/gtk3/view", "gtk_tree_view_new");
  zx_set(api, "gtk_tree_view_new", v_gtk_tree_view_new);
  zxv_export("gtk_tree_view_new", v_gtk_tree_view_new);
  Value v_gtk_tree_view_remove_column =
      zx_import("ziran/gtk3/view", "gtk_tree_view_remove_column");
  zx_set(api, "gtk_tree_view_remove_column", v_gtk_tree_view_remove_column);
  zxv_export("gtk_tree_view_remove_column", v_gtk_tree_view_remove_column);
  Value v_gtk_tree_view_set_cursor =
      zx_import("ziran/gtk3/view", "gtk_tree_view_set_cursor");
  zx_set(api, "gtk_tree_view_set_cursor", v_gtk_tree_view_set_cursor);
  zxv_export("gtk_tree_view_set_cursor", v_gtk_tree_view_set_cursor);
  Value v_gtk_widget_get_accessible =
      zx_import("ziran/gtk3/view", "gtk_widget_get_accessible");
  zx_set(api, "gtk_widget_get_accessible", v_gtk_widget_get_accessible);
  zxv_export("gtk_widget_get_accessible", v_gtk_widget_get_accessible);
  Value v_gtk_widget_get_allocated_width =
      zx_import("ziran/gtk3/view", "gtk_widget_get_allocated_width");
  zx_set(api, "gtk_widget_get_allocated_width", v_gtk_widget_get_allocated_width);
  zxv_export("gtk_widget_get_allocated_width", v_gtk_widget_get_allocated_width);
  Value v_gtk_widget_get_allocation =
      zx_import("ziran/gtk3/view", "gtk_widget_get_allocation");
  zx_set(api, "gtk_widget_get_allocation", v_gtk_widget_get_allocation);
  zxv_export("gtk_widget_get_allocation", v_gtk_widget_get_allocation);
  Value v_gtk_widget_get_preferred_width =
      zx_import("ziran/gtk3/view", "gtk_widget_get_preferred_width");
  zx_set(api, "gtk_widget_get_preferred_width", v_gtk_widget_get_preferred_width);
  zxv_export("gtk_widget_get_preferred_width", v_gtk_widget_get_preferred_width);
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
  Value v_gtk_widget_set_size_request =
      zx_import("ziran/gtk3/view", "gtk_widget_set_size_request");
  zx_set(api, "gtk_widget_set_size_request", v_gtk_widget_set_size_request);
  zxv_export("gtk_widget_set_size_request", v_gtk_widget_set_size_request);
  Value v_gtk_widget_show = zx_import("ziran/gtk3/view", "gtk_widget_show");
  zx_set(api, "gtk_widget_show", v_gtk_widget_show);
  zxv_export("gtk_widget_show", v_gtk_widget_show);
  Value v_gtk_widget_show_all = zx_import("ziran/gtk3/view", "gtk_widget_show_all");
  zx_set(api, "gtk_widget_show_all", v_gtk_widget_show_all);
  zxv_export("gtk_widget_show_all", v_gtk_widget_show_all);
  Value v_gtk_widget_size_allocate =
      zx_import("ziran/gtk3/view", "gtk_widget_size_allocate");
  zx_set(api, "gtk_widget_size_allocate", v_gtk_widget_size_allocate);
  zxv_export("gtk_widget_size_allocate", v_gtk_widget_size_allocate);
  zxv_export("Library", api);
}
