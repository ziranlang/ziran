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
  Value v_dateDays = zx_import("ziran/duckdb/duckdb", "dateDays");
  zx_set(api, "dateDays", v_dateDays);
  zxv_export("dateDays", v_dateDays);
  Value v_hugeHigh = zx_import("ziran/duckdb/duckdb", "hugeHigh");
  zx_set(api, "hugeHigh", v_hugeHigh);
  zxv_export("hugeHigh", v_hugeHigh);
  Value v_rowValid = zx_import("ziran/duckdb/duckdb", "rowValid");
  zx_set(api, "rowValid", v_rowValid);
  zxv_export("rowValid", v_rowValid);
  Value v_timeMicros = zx_import("ziran/duckdb/duckdb", "timeMicros");
  zx_set(api, "timeMicros", v_timeMicros);
  zxv_export("timeMicros", v_timeMicros);
  Value v_timestampDays = zx_import("ziran/duckdb/duckdb", "timestampDays");
  zx_set(api, "timestampDays", v_timestampDays);
  zxv_export("timestampDays", v_timestampDays);
  zxv_export("Library", api);
}
