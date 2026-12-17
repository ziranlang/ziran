#include <zx.h>

int main(void) {
  Value reply = zx_import("../../../modules/rpc/reply.ts", "revisionReply");
  Value response = zx_call(reply, "{\"status\":\"ok\",\"data\":{\"revision\":\"r2\"}}");
  if (zx_equal(zx_get(response, "status"), "ok")) {
    zxv_print(zx_get(response, "revision"));
  }
  zxv_print(zx_get(zx_call(reply, "not json"), "status"));
  return 0;
}
