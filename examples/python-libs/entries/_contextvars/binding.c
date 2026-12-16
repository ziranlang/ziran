#include <zx.h>

static void zx_module_init(void) {
  Value api = zx_object();
  zx_set(
      api, "ContextVar",
      zx_import("../../../../modules/python-contextvars/contextvars.c", "ContextVar"));
  zxv_export("Library", api, "{ ContextVar: any }");
}
