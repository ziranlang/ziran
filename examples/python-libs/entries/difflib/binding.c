#include <zx.h>

static void zx_module_init(void) {
  Value api = zx_object();
  zx_set(api, "SequenceMatcher",
         zx_import("ziran/python-difflib/difflib", "SequenceMatcher"));
  zxv_export("Library", api);
}
