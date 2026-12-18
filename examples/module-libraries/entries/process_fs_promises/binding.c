#include <zx.h>

static Value is_undefined(Value value) {
  return zx_bool(zxv_equal(value, zxv_undefined()));
}

static void zx_module_init(void) {
  Value api = zx_object();
  zx_set(api, "_isUndefined", zxv_callback(is_undefined));
  zxv_export("_isUndefined", zx_get(api, "_isUndefined"));
  zxv_export("_record", zx_get(zx_import("../../../python-libs/values.c", "Values"), "record"));
  Value _fixture_scratch_inputs_ts_scratch =
      zx_import("../../scratch-inputs.ts", "scratch");
  zx_set(api, "_fixture_scratch_inputs_ts_scratch", _fixture_scratch_inputs_ts_scratch);
  zxv_export("_fixture_scratch_inputs_ts_scratch", _fixture_scratch_inputs_ts_scratch);
  zx_set(api, "_subscribe", zx_import("../../async-values.c", "subscribe"));
  zxv_export("_subscribe", zx_get(api, "_subscribe"));
  Value v_appendFile =
      zx_import("../../../../modules/process/fs-promises.ts", "appendFile");
  zx_set(api, "appendFile", v_appendFile);
  zxv_export("appendFile", v_appendFile);
  Value v_readFile =
      zx_import("../../../../modules/process/fs-promises.ts", "readFile");
  zx_set(api, "readFile", v_readFile);
  zxv_export("readFile", v_readFile);
  Value v_writeFile =
      zx_import("../../../../modules/process/fs-promises.ts", "writeFile");
  zx_set(api, "writeFile", v_writeFile);
  zxv_export("writeFile", v_writeFile);
  zxv_export("Library", api);
}
