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
  Value _fixture_entries_storage_client_inputs_ts_transport =
      zx_import("../../entries/storage_client/inputs.ts", "transport");
  zx_set(api, "_fixture_entries_storage_client_inputs_ts_transport",
         _fixture_entries_storage_client_inputs_ts_transport);
  zxv_export("_fixture_entries_storage_client_inputs_ts_transport",
             _fixture_entries_storage_client_inputs_ts_transport, "any");
  zx_set(api, "_sleep", zx_import("../../../../modules/process/process.ts", "sleep"));
  zxv_export("_sleep", zx_get(api, "_sleep"), "(milliseconds: number) => boolean");
  Value v_documentClient =
      zx_import("../../../../modules/storage/client.ts", "documentClient");
  zx_set(api, "documentClient", v_documentClient);
  zxv_export("documentClient", v_documentClient, "any");
  zxv_export("Library", api,
             "{ _isUndefined(value: any): boolean; _sleep(milliseconds: number): "
             "boolean; documentClient: any; "
             "_fixture_entries_storage_client_inputs_ts_transport: any }");
}
