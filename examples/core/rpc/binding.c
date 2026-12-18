#include <zx.h>

static void zx_module_init(void) {
  Value reply = zx_import("ziran/rpc/reply.ts", "revisionReply");
  zxv_export("revisionReply", reply);
  Value api = zx_props("revisionReply", reply);
  zxv_export("Rpc", api);
}
