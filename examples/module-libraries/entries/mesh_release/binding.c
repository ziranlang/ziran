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
  Value v_compare = zx_import("../../../../modules/mesh/release.ts", "compare");
  zx_set(api, "compare", v_compare);
  zxv_export("compare", v_compare, "any");
  Value v_sha256Matches =
      zx_import("../../../../modules/mesh/release.ts", "sha256Matches");
  zx_set(api, "sha256Matches", v_sha256Matches);
  zxv_export("sha256Matches", v_sha256Matches, "any");
  Value v_versionValid =
      zx_import("../../../../modules/mesh/release.ts", "versionValid");
  zx_set(api, "versionValid", v_versionValid);
  zxv_export("versionValid", v_versionValid, "any");
  zxv_export("Library", api,
             "{ _isUndefined(value: any): boolean; compare: any; sha256Matches: any; "
             "versionValid: any }");
}
