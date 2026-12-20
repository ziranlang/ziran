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
  Value _fixture_entries_time_sky_round_ts_rounded =
      zx_import("../../entries/time_sky/round.ts", "rounded");
  zx_set(api, "_fixture_entries_time_sky_round_ts_rounded",
         _fixture_entries_time_sky_round_ts_rounded);
  zxv_export("_fixture_entries_time_sky_round_ts_rounded",
             _fixture_entries_time_sky_round_ts_rounded);
  Value v_moonLongitude = zx_import("../../../../modules/time/sky.ts", "moonLongitude");
  zx_set(api, "moonLongitude", v_moonLongitude);
  zxv_export("moonLongitude", v_moonLongitude);
  Value v_moonPhase = zx_import("../../../../modules/time/sky.ts", "moonPhase");
  zx_set(api, "moonPhase", v_moonPhase);
  zxv_export("moonPhase", v_moonPhase);
  Value v_sunLongitude = zx_import("../../../../modules/time/sky.ts", "sunLongitude");
  zx_set(api, "sunLongitude", v_sunLongitude);
  zxv_export("sunLongitude", v_sunLongitude);
  zxv_export("Library", api);
}
