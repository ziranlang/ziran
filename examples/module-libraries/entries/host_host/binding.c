#include <zx.h>

static Value is_undefined(Value value) {
  return zx_bool(zxv_equal(value, zxv_undefined()));
}

static void zx_module_init(void) {
  Value api = zx_object();
  zx_set(api, "_isUndefined", zxv_callback(is_undefined));
  zxv_export("_isUndefined", zx_get(api, "_isUndefined"));
  zxv_export("_record", zx_get(zx_import("../../../python-libs/values.c", "Values"), "record"));
  Value _fixture_host_inputs_ts_declareProviders =
      zx_import("../../host-inputs.ts", "declareProviders");
  zx_set(api, "_fixture_host_inputs_ts_declareProviders",
         _fixture_host_inputs_ts_declareProviders);
  zxv_export("_fixture_host_inputs_ts_declareProviders", _fixture_host_inputs_ts_declareProviders);
  Value _fixture_host_inputs_ts_parse = zx_import("../../host-inputs.ts", "parse");
  zx_set(api, "_fixture_host_inputs_ts_parse", _fixture_host_inputs_ts_parse);
  zxv_export("_fixture_host_inputs_ts_parse", _fixture_host_inputs_ts_parse);
  Value v_service = zx_import("../../../../modules/host/host.ts", "service");
  zx_set(api, "service", v_service);
  zxv_export("service", v_service);
  Value v_valueService = zx_import("../../../../modules/host/host.ts", "valueService");
  zx_set(api, "valueService", v_valueService);
  zxv_export("valueService", v_valueService);
  zxv_export("Library", api);
}
