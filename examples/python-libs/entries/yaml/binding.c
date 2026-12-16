#include <zx.h>

static void zx_module_init(void) {
  Value api = zx_object();
  zx_set(api, "safe_load", zx_import("../../../../modules/pyyaml/yaml.c", "safe_load"));
  zxv_export("Library", api, "{ safe_load: any }");
}
