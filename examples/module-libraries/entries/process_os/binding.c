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
  Value v_homedir = zx_import("../../../../modules/process/os.ts", "homedir");
  zx_set(api, "homedir", v_homedir);
  zxv_export("homedir", v_homedir, "any");
  Value v_hostname = zx_import("../../../../modules/process/os.ts", "hostname");
  zx_set(api, "hostname", v_hostname);
  zxv_export("hostname", v_hostname, "any");
  zxv_export("Library", api,
             "{ _isUndefined(value: any): boolean; homedir: any; hostname: any }");
}
