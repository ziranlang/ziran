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
  Value _fixture_catalog_inputs_ts_catalogs =
      zx_import("../../catalog-inputs.ts", "catalogs");
  zx_set(api, "_fixture_catalog_inputs_ts_catalogs",
         _fixture_catalog_inputs_ts_catalogs);
  zxv_export("_fixture_catalog_inputs_ts_catalogs",
             _fixture_catalog_inputs_ts_catalogs);
  Value v_createResourceI18n = zx_import("ziran/i18n/resources", "createResourceI18n");
  zx_set(api, "createResourceI18n", v_createResourceI18n);
  zxv_export("createResourceI18n", v_createResourceI18n);
  zxv_export("Library", api);
}
