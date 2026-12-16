#include <zx.h>

static void zx_module_init(void) {
  Value api = zx_object();
  zx_set(api, "CANCEL",
         zx_import("../../../../modules/tkinter/tkinter_messagebox.c", "CANCEL"));
  zx_set(api, "OK",
         zx_import("../../../../modules/tkinter/tkinter_messagebox.c", "OK"));
  zx_set(api, "askokcancel",
         zx_import("../../../../modules/tkinter/tkinter_messagebox.c", "askokcancel"));
  zx_set(api, "askquestion",
         zx_import("../../../../modules/tkinter/tkinter_messagebox.c", "askquestion"));
  zxv_export("Library", api,
             "{ CANCEL: any; OK: any; askokcancel: any; askquestion: any }");
}
