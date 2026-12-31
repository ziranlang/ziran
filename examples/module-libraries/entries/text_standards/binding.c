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
  Value v_boundaries = zx_import("ziran/text/standards", "boundaries");
  zx_set(api, "boundaries", v_boundaries);
  zxv_export("boundaries", v_boundaries);
  Value v_transform = zx_import("ziran/text/standards", "transform");
  zx_set(api, "transform", v_transform);
  zxv_export("transform", v_transform);
  Value v_visualOrder = zx_import("ziran/text/standards", "visualOrder");
  zx_set(api, "visualOrder", v_visualOrder);
  zxv_export("visualOrder", v_visualOrder);
  zxv_export("Library", api);
}
