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
  Value _fixture_runtime_inputs_ts_toneResource =
      zx_import("../../runtime-inputs.ts", "toneResource");
  zx_set(api, "_fixture_runtime_inputs_ts_toneResource",
         _fixture_runtime_inputs_ts_toneResource);
  zxv_export("_fixture_runtime_inputs_ts_toneResource",
             _fixture_runtime_inputs_ts_toneResource, "any");
  Value _fixture_runtime_inputs_ts_voicePlaying =
      zx_import("../../runtime-inputs.ts", "voicePlaying");
  zx_set(api, "_fixture_runtime_inputs_ts_voicePlaying",
         _fixture_runtime_inputs_ts_voicePlaying);
  zxv_export("_fixture_runtime_inputs_ts_voicePlaying",
             _fixture_runtime_inputs_ts_voicePlaying, "any");
  Value v_audio = zx_import("../../../../modules/gdx/audio.c", "audio");
  zx_set(api, "audio", v_audio);
  zxv_export("audio", v_audio, "any");
  zxv_export("Library", api,
             "{ _isUndefined(value: any): boolean; audio: any; "
             "_fixture_runtime_inputs_ts_toneResource: any; "
             "_fixture_runtime_inputs_ts_voicePlaying: any }");
}
