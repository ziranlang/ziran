#include <zx.h>

static void zx_module_init(void) {
  Value api = zx_object();
  zx_set(api, "HAVE_ARGUMENT",
         zx_import("../../../../modules/python/opcode_metadata.c", "HAVE_ARGUMENT"));
  zx_set(api, "MIN_INSTRUMENTED_OPCODE",
         zx_import("../../../../modules/python/opcode_metadata.c",
                   "MIN_INSTRUMENTED_OPCODE"));
  zx_set(api, "_specializations",
         zx_import("../../../../modules/python/opcode_metadata.c", "_specializations"));
  zx_set(
      api, "_specialized_opmap",
      zx_import("../../../../modules/python/opcode_metadata.c", "_specialized_opmap"));
  zx_set(api, "opmap",
         zx_import("../../../../modules/python/opcode_metadata.c", "opmap"));
  zxv_export("Library", api,
             "{ HAVE_ARGUMENT: any; MIN_INSTRUMENTED_OPCODE: any; _specializations: "
             "any; _specialized_opmap: any; opmap: any }");
}
