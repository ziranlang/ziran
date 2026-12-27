#include <zx.h>

static void zx_module_init(void) {
  Value api = zx_object();
  zx_set(api, "O_RDWR", zx_import("ziran/python/os", "O_RDWR"));
  zx_set(api, "WEXITSTATUS", zx_import("ziran/python/os", "WEXITSTATUS"));
  zx_set(api, "WIFEXITED", zx_import("ziran/python/os", "WIFEXITED"));
  zx_set(api, "fspath", zx_import("ziran/python/os", "fspath"));
  zx_set(api, "waitstatus_to_exitcode",
         zx_import("ziran/python/os", "waitstatus_to_exitcode"));
  zxv_export("Library", api);
}
