#include <zx.h>

static Value is_undefined(Value value) {
  return zx_bool(zxv_equal(value, zxv_undefined()));
}

static void zx_module_init(void) {
  Value api = zx_object();
  zx_set(api, "_isUndefined", zxv_callback(is_undefined));
  zxv_export("_isUndefined", zx_get(api, "_isUndefined"), "(value: any) => boolean");
  zxv_export("_record",
             zx_get(zx_import("../../../python-libs/values.c", "Values"), "record"),
             "(...pairs: any[]) => any");
  Value _fixture_scratch_inputs_ts_scratch =
      zx_import("../../scratch-inputs.ts", "scratch");
  zx_set(api, "_fixture_scratch_inputs_ts_scratch", _fixture_scratch_inputs_ts_scratch);
  zxv_export("_fixture_scratch_inputs_ts_scratch", _fixture_scratch_inputs_ts_scratch,
             "any");
  Value v_appendFileSync =
      zx_import("../../../../modules/process/fs.ts", "appendFileSync");
  zx_set(api, "appendFileSync", v_appendFileSync);
  zxv_export("appendFileSync", v_appendFileSync, "any");
  Value v_existsSync = zx_import("../../../../modules/process/fs.ts", "existsSync");
  zx_set(api, "existsSync", v_existsSync);
  zxv_export("existsSync", v_existsSync, "any");
  Value v_readFileSync = zx_import("../../../../modules/process/fs.ts", "readFileSync");
  zx_set(api, "readFileSync", v_readFileSync);
  zxv_export("readFileSync", v_readFileSync, "any");
  Value v_statSync = zx_import("../../../../modules/process/fs.ts", "statSync");
  zx_set(api, "statSync", v_statSync);
  zxv_export("statSync", v_statSync, "any");
  Value v_unlinkSync = zx_import("../../../../modules/process/fs.ts", "unlinkSync");
  zx_set(api, "unlinkSync", v_unlinkSync);
  zxv_export("unlinkSync", v_unlinkSync, "any");
  Value v_writeFileSync =
      zx_import("../../../../modules/process/fs.ts", "writeFileSync");
  zx_set(api, "writeFileSync", v_writeFileSync);
  zxv_export("writeFileSync", v_writeFileSync, "any");
  zxv_export("Library", api,
             "{ _isUndefined(value: any): boolean; appendFileSync: any; existsSync: "
             "any; readFileSync: any; statSync: any; unlinkSync: any; writeFileSync: "
             "any; _fixture_scratch_inputs_ts_scratch: any }");
}
