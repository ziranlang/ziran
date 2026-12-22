#include <zx.h>

static void zx_module_init(void) {
  Value api = zx_object();
  zx_set(api, "get_intrinsic1_descs",
         zx_import("ziran/python/opcode", "get_intrinsic1_descs"));
  zx_set(api, "get_intrinsic2_descs",
         zx_import("ziran/python/opcode", "get_intrinsic2_descs"));
  zx_set(api, "get_nb_ops", zx_import("ziran/python/opcode", "get_nb_ops"));
  zx_set(api, "get_specialization_stats",
         zx_import("ziran/python/opcode", "get_specialization_stats"));
  zx_set(api, "has_arg", zx_import("ziran/python/opcode", "has_arg"));
  zx_set(api, "has_const", zx_import("ziran/python/opcode", "has_const"));
  zx_set(api, "has_jump", zx_import("ziran/python/opcode", "has_jump"));
  zx_set(api, "has_local", zx_import("ziran/python/opcode", "has_local"));
  zx_set(api, "is_valid", zx_import("ziran/python/opcode", "is_valid"));
  zx_set(api, "stack_effect", zx_import("ziran/python/opcode", "stack_effect"));
  zxv_export("Library", api);
}
