#include <zx.h>

static Value is_undefined(Value value) {
  return zx_bool(zxv_equal(value, zxv_undefined()));
}

static void zx_module_init(void) {
  Value api = zx_object();
  zx_set(api, "_isUndefined", zxv_callback(is_undefined));
  zxv_export("_isUndefined", zx_get(api, "_isUndefined"));
  zxv_export("_record", zx_get(zx_import("../../../python-libs/values.c", "Values"), "record"));
  Value _fixture_host_inputs_ts_toneBytes =
      zx_import("../../host-inputs.ts", "toneBytes");
  zx_set(api, "_fixture_host_inputs_ts_toneBytes", _fixture_host_inputs_ts_toneBytes);
  zxv_export("_fixture_host_inputs_ts_toneBytes", _fixture_host_inputs_ts_toneBytes);
  Value _fixture_host_inputs_ts_toneResource =
      zx_import("../../host-inputs.ts", "toneResource");
  zx_set(api, "_fixture_host_inputs_ts_toneResource",
         _fixture_host_inputs_ts_toneResource);
  zxv_export("_fixture_host_inputs_ts_toneResource", _fixture_host_inputs_ts_toneResource);
  Value v_duration = zx_import("../../../../modules/audio/audio.ts", "duration");
  zx_set(api, "duration", v_duration);
  zxv_export("duration", v_duration);
  Value v_isPlaying = zx_import("../../../../modules/audio/audio.ts", "isPlaying");
  zx_set(api, "isPlaying", v_isPlaying);
  zxv_export("isPlaying", v_isPlaying);
  Value v_load = zx_import("../../../../modules/audio/audio.ts", "load");
  zx_set(api, "load", v_load);
  zxv_export("load", v_load);
  Value v_release = zx_import("../../../../modules/audio/audio.ts", "release");
  zx_set(api, "release", v_release);
  zxv_export("release", v_release);
  zxv_export("Library", api);
}
