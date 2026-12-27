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
  Value v_Affine2 = zx_import("ziran/gdx/math", "Affine2");
  zx_set(api, "Affine2", v_Affine2);
  zxv_export("Affine2", v_Affine2);
  Value v_CumulativeDistribution =
      zx_import("ziran/gdx/math", "CumulativeDistribution");
  zx_set(api, "CumulativeDistribution", v_CumulativeDistribution);
  zxv_export("CumulativeDistribution", v_CumulativeDistribution);
  Value v_FloatCounter = zx_import("ziran/gdx/math", "FloatCounter");
  zx_set(api, "FloatCounter", v_FloatCounter);
  zxv_export("FloatCounter", v_FloatCounter);
  Value v_MathUtils = zx_import("ziran/gdx/math", "MathUtils");
  zx_set(api, "MathUtils", v_MathUtils);
  zxv_export("MathUtils", v_MathUtils);
  Value v_Matrix3 = zx_import("ziran/gdx/math", "Matrix3");
  zx_set(api, "Matrix3", v_Matrix3);
  zxv_export("Matrix3", v_Matrix3);
  Value v_Matrix4 = zx_import("ziran/gdx/math", "Matrix4");
  zx_set(api, "Matrix4", v_Matrix4);
  zxv_export("Matrix4", v_Matrix4);
  Value v_Quaternion = zx_import("ziran/gdx/math", "Quaternion");
  zx_set(api, "Quaternion", v_Quaternion);
  zxv_export("Quaternion", v_Quaternion);
  Value v_RandomXS128 = zx_import("ziran/gdx/math", "RandomXS128");
  zx_set(api, "RandomXS128", v_RandomXS128);
  zxv_export("RandomXS128", v_RandomXS128);
  zxv_export("Library", api);
}
