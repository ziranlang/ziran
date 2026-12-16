#include <zx.h>

static void zx_module_init(void) {
  Value api = zx_object();
  zx_set(api, "Tk", zx_import("../../../../modules/tkinter/tkinter.c", "Tk"));
  zxv_export("Library", api, "{ Tk: any }");
}
