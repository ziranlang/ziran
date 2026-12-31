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
  Value v_clear = zx_import("ziran/records/keymap", "clear");
  zx_set(api, "clear", v_clear);
  zxv_export("clear", v_clear);
  Value v_copy = zx_import("ziran/records/keymap", "copy");
  zx_set(api, "copy", v_copy);
  zxv_export("copy", v_copy);
  Value v_create = zx_import("ziran/records/keymap", "create");
  zx_set(api, "create", v_create);
  zxv_export("create", v_create);
  Value v_entries = zx_import("ziran/records/keymap", "entries");
  zx_set(api, "entries", v_entries);
  zxv_export("entries", v_entries);
  Value v_erase = zx_import("ziran/records/keymap", "erase");
  zx_set(api, "erase", v_erase);
  zxv_export("erase", v_erase);
  Value v_lookup = zx_import("ziran/records/keymap", "lookup");
  zx_set(api, "lookup", v_lookup);
  zxv_export("lookup", v_lookup);
  Value v_put = zx_import("ziran/records/keymap", "put");
  zx_set(api, "put", v_put);
  zxv_export("put", v_put);
  Value v_recentSlots = zx_import("ziran/records/keymap", "recentSlots");
  zx_set(api, "recentSlots", v_recentSlots);
  zxv_export("recentSlots", v_recentSlots);
  Value v_size = zx_import("ziran/records/keymap", "size");
  zx_set(api, "size", v_size);
  zxv_export("size", v_size);
  zxv_export("Library", api);
}
