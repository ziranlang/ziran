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
  Value v_gtk3_rectangle = zx_import("ziran/gtk3/view", "gtk3_rectangle");
  zx_set(api, "gtk3_rectangle", v_gtk3_rectangle);
  zxv_export("gtk3_rectangle", v_gtk3_rectangle);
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
  zxv_export("Library", api);
}
