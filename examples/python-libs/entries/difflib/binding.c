#include <zx.h>

static void zx_module_init(void) {
  Value api = zx_object();
  zx_set(api, "SequenceMatcher",
         zx_import("../../../../modules/python-difflib/difflib.c", "SequenceMatcher"));
  zxv_export("Library", api, "{ SequenceMatcher: any }");
}
