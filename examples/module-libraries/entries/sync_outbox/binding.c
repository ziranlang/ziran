#include <zx.h>

static Value is_undefined(Value value) {
  return zx_bool(zxv_equal(value, zxv_undefined()));
}

static void zx_module_init(void) {
  Value api = zx_object();
  zx_set(api, "_isUndefined", zxv_callback(is_undefined));
  zxv_export("_isUndefined", zx_get(api, "_isUndefined"));
  zxv_export("_record", zx_get(zx_import("../../../python-libs/values.c", "Values"), "record"));
  Value v_acknowledge = zx_import("../../../../modules/sync/outbox.ts", "acknowledge");
  zx_set(api, "acknowledge", v_acknowledge);
  zxv_export("acknowledge", v_acknowledge);
  Value v_emptyOutbox = zx_import("../../../../modules/sync/outbox.ts", "emptyOutbox");
  zx_set(api, "emptyOutbox", v_emptyOutbox);
  zxv_export("emptyOutbox", v_emptyOutbox);
  Value v_enqueue = zx_import("../../../../modules/sync/outbox.ts", "enqueue");
  zx_set(api, "enqueue", v_enqueue);
  zxv_export("enqueue", v_enqueue);
  Value v_validOutbox = zx_import("../../../../modules/sync/outbox.ts", "validOutbox");
  zx_set(api, "validOutbox", v_validOutbox);
  zxv_export("validOutbox", v_validOutbox);
  zxv_export("Library", api);
}
