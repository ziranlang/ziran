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
  Value v_clamp = zx_import("../../../../modules/math/math.ts", "clamp");
  zx_set(api, "clamp", v_clamp);
  zxv_export("clamp", v_clamp, "any");
  Value v_gcd = zx_import("../../../../modules/math/math.ts", "gcd");
  zx_set(api, "gcd", v_gcd);
  zxv_export("gcd", v_gcd, "any");
  Value v_isqrt = zx_import("../../../../modules/math/math.ts", "isqrt");
  zx_set(api, "isqrt", v_isqrt);
  zxv_export("isqrt", v_isqrt, "any");
  Value v_lcm = zx_import("../../../../modules/math/math.ts", "lcm");
  zx_set(api, "lcm", v_lcm);
  zxv_export("lcm", v_lcm, "any");
  zxv_export("Library", api,
             "{ _isUndefined(value: any): boolean; clamp: any; gcd: any; isqrt: any; "
             "lcm: any }");
}
