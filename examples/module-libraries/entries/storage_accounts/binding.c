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
  Value _fixture_entries_storage_accounts_inputs_ts_localDocuments =
      zx_import("../../entries/storage_accounts/inputs.ts", "localDocuments");
  zx_set(api, "_fixture_entries_storage_accounts_inputs_ts_localDocuments",
         _fixture_entries_storage_accounts_inputs_ts_localDocuments);
  zxv_export("_fixture_entries_storage_accounts_inputs_ts_localDocuments",
             _fixture_entries_storage_accounts_inputs_ts_localDocuments, "any");
  zx_set(api, "_sleep", zx_import("../../../../modules/process/process.ts", "sleep"));
  zxv_export("_sleep", zx_get(api, "_sleep"), "(milliseconds: number) => boolean");
  Value v_accountDocuments =
      zx_import("../../../../modules/storage/accounts.ts", "accountDocuments");
  zx_set(api, "accountDocuments", v_accountDocuments);
  zxv_export("accountDocuments", v_accountDocuments, "any");
  zxv_export("Library", api,
             "{ _isUndefined(value: any): boolean; _sleep(milliseconds: number): "
             "boolean; accountDocuments: any; "
             "_fixture_entries_storage_accounts_inputs_ts_localDocuments: any }");
}
