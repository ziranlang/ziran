#include <zx.h>

static void zx_module_init(void) {
  Value api = zx_object();
  zx_set(api, "HAVE_ARGUMENT",
         zx_import("ziran/python/opcode_metadata", "HAVE_ARGUMENT"));
  zx_set(api, "MIN_INSTRUMENTED_OPCODE",
         zx_import("ziran/python/opcode_metadata", "MIN_INSTRUMENTED_OPCODE"));
  zx_set(api, "_specializations",
         zx_import("ziran/python/opcode_metadata", "_specializations"));
  zx_set(api, "_specialized_opmap",
         zx_import("ziran/python/opcode_metadata", "_specialized_opmap"));
  zx_set(api, "opmap", zx_import("ziran/python/opcode_metadata", "opmap"));
  zxv_export("Library", api);
}
