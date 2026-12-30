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
  Value v_dropShaderProgram = zx_import("ziran/graphics/shader", "dropShaderProgram");
  zx_set(api, "dropShaderProgram", v_dropShaderProgram);
  zxv_export("dropShaderProgram", v_dropShaderProgram);
  Value v_shaderDiagnostic = zx_import("ziran/graphics/shader", "shaderDiagnostic");
  zx_set(api, "shaderDiagnostic", v_shaderDiagnostic);
  zxv_export("shaderDiagnostic", v_shaderDiagnostic);
  Value v_submitShaderProgram =
      zx_import("ziran/graphics/shader", "submitShaderProgram");
  zx_set(api, "submitShaderProgram", v_submitShaderProgram);
  zxv_export("submitShaderProgram", v_submitShaderProgram);
  Value v_validateShader = zx_import("ziran/graphics/shader", "validateShader");
  zx_set(api, "validateShader", v_validateShader);
  zxv_export("validateShader", v_validateShader);
  zxv_export("Library", api);
}
