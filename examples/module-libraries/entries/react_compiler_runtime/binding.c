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
  Value _fixture_react_entries_ts_renderCached =
      zx_import("../../react-entries.ts", "renderCached");
  zx_set(api, "_fixture_react_entries_ts_renderCached",
         _fixture_react_entries_ts_renderCached);
  zxv_export("_fixture_react_entries_ts_renderCached",
             _fixture_react_entries_ts_renderCached);
  Value v_c = zx_import("../../../../modules/react/compiler-runtime.c", "c");
  zx_set(api, "c", v_c);
  zxv_export("c", v_c);
  zxv_export("Library", api);
}
