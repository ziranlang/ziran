#include <zx.h>

static void zx_module_init(void) {
  zxv_export("Tk", zx_props("Tk", zx_import("../../modules/tkinter/tkinter.c", "Tk")),
             "{ Tk(): any }");
}
