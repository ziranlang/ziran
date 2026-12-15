#include <ziran_value.h>

/* All frontends call the same DOM host operation through this test binding. */
static zx_value observe(zx_value context, zx_value arguments) {
  (void)context;
  zx_value function = zxv_import("./observe.ts", "observe");
  return zxv_call(function, arguments);
}

static void zx_module_init(void) {
  zx_value api = zxv_object();
  zxv_set(api, zxv_string("observe"), zxv_bind(observe, zxv_undefined()));
  zxv_export("Xml", api, "{ observe(text: string): string }");
}
