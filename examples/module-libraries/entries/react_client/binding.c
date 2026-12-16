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
  Value _fixture_dom_inputs_ts_container =
      zx_import("../../dom-inputs.ts", "container");
  zx_set(api, "_fixture_dom_inputs_ts_container", _fixture_dom_inputs_ts_container);
  zxv_export("_fixture_dom_inputs_ts_container", _fixture_dom_inputs_ts_container,
             "any");
  Value v_createRoot = zx_import("../../../../modules/react/client.c", "createRoot");
  zx_set(api, "createRoot", v_createRoot);
  zxv_export("createRoot", v_createRoot, "any");
  Value v_hydrateRoot = zx_import("../../../../modules/react/client.c", "hydrateRoot");
  zx_set(api, "hydrateRoot", v_hydrateRoot);
  zxv_export("hydrateRoot", v_hydrateRoot, "any");
  zxv_export("Library", api,
             "{ _isUndefined(value: any): boolean; createRoot: any; hydrateRoot: any; "
             "_fixture_dom_inputs_ts_container: any }");
}
