#include <zx.h>

static Value is_undefined(Value value) {
  return zx_bool(zxv_equal(value, zxv_undefined()));
}

static void zx_module_init(void) {
  Value api = zx_object();
  zx_set(api, "_isUndefined", zxv_callback(is_undefined));
  zxv_export("_isUndefined", zx_get(api, "_isUndefined"));
  zxv_export("_record", zx_get(zx_import("../../../python-libs/values.c", "Values"), "record"));
  Value v_reply = zx_import("../../../../modules/rpc/reply.ts", "reply");
  zx_set(api, "reply", v_reply);
  zxv_export("reply", v_reply);
  Value v_revisionReply =
      zx_import("../../../../modules/rpc/reply.ts", "revisionReply");
  zx_set(api, "revisionReply", v_revisionReply);
  zxv_export("revisionReply", v_revisionReply);
  zxv_export("Library", api);
}
