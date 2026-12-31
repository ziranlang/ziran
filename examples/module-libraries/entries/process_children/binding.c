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
  Value _fixture_ziran_process_process_wait =
      zx_import("ziran/process/process", "wait");
  zx_set(api, "_fixture_ziran_process_process_wait",
         _fixture_ziran_process_process_wait);
  zxv_export("_fixture_ziran_process_process_wait",
             _fixture_ziran_process_process_wait);
  Value v_poll = zx_import("ziran/process/children", "poll");
  zx_set(api, "poll", v_poll);
  zxv_export("poll", v_poll);
  Value v_spawn = zx_import("ziran/process/children", "spawn");
  zx_set(api, "spawn", v_spawn);
  zxv_export("spawn", v_spawn);
  zxv_export("Library", api);
}
