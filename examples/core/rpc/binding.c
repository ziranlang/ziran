#include <zx.h>

static void zx_module_init(void) {
  Value reply = zx_import("../../../modules/rpc/reply.ts", "revisionReply");
  zxv_export("revisionReply", reply, "(text: string) => any");
  Value api = zx_props("revisionReply", reply);
  zxv_export("Rpc", api, "{ revisionReply(text: string): any }");
}
