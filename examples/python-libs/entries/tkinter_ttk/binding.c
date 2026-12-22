#include <zx.h>

static void zx_module_init(void) {
  Value api = zx_object();
  zx_set(api, "Button", zx_import("ziran/tkinter/tkinter_ttk", "Button"));
  zxv_export("Library", api);
}
