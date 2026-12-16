#include <zx.h>

static void zx_module_init(void) {
  Value api = zx_object();
  zx_set(api, "Button",
         zx_import("../../../../modules/tkinter/tkinter_ttk.c", "Button"));
  zxv_export("Library", api, "{ Button: any }");
}
