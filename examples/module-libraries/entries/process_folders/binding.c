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
  Value _fixture_scratch_inputs_ts_scratch =
      zx_import("../../scratch-inputs.ts", "scratch");
  zx_set(api, "_fixture_scratch_inputs_ts_scratch", _fixture_scratch_inputs_ts_scratch);
  zxv_export("_fixture_scratch_inputs_ts_scratch", _fixture_scratch_inputs_ts_scratch);
  Value _fixture_ziran_process_fs_mkdirSync =
      zx_import("ziran/process/fs", "mkdirSync");
  zx_set(api, "_fixture_ziran_process_fs_mkdirSync",
         _fixture_ziran_process_fs_mkdirSync);
  zxv_export("_fixture_ziran_process_fs_mkdirSync",
             _fixture_ziran_process_fs_mkdirSync);
  Value _fixture_ziran_process_fs_rmSync = zx_import("ziran/process/fs", "rmSync");
  zx_set(api, "_fixture_ziran_process_fs_rmSync", _fixture_ziran_process_fs_rmSync);
  zxv_export("_fixture_ziran_process_fs_rmSync", _fixture_ziran_process_fs_rmSync);
  Value _fixture_ziran_process_fs_writeFileSync =
      zx_import("ziran/process/fs", "writeFileSync");
  zx_set(api, "_fixture_ziran_process_fs_writeFileSync",
         _fixture_ziran_process_fs_writeFileSync);
  zxv_export("_fixture_ziran_process_fs_writeFileSync",
             _fixture_ziran_process_fs_writeFileSync);
  Value v_copy = zx_import("ziran/process/folders", "copy");
  zx_set(api, "copy", v_copy);
  zxv_export("copy", v_copy);
  Value v_resolve = zx_import("ziran/process/folders", "resolve");
  zx_set(api, "resolve", v_resolve);
  zxv_export("resolve", v_resolve);
  Value v_walk = zx_import("ziran/process/folders", "walk");
  zx_set(api, "walk", v_walk);
  zxv_export("walk", v_walk);
  zxv_export("Library", api);
}
