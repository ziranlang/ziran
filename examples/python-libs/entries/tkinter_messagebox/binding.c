#include <zx.h>

static void zx_module_init(void) {
  Value api = zx_object();
  zx_set(api, "CANCEL", zx_import("ziran/tkinter/tkinter_messagebox", "CANCEL"));
  zx_set(api, "OK", zx_import("ziran/tkinter/tkinter_messagebox", "OK"));
  zx_set(api, "askokcancel",
         zx_import("ziran/tkinter/tkinter_messagebox", "askokcancel"));
  zx_set(api, "askquestion",
         zx_import("ziran/tkinter/tkinter_messagebox", "askquestion"));
  zxv_export("Library", api);
}
