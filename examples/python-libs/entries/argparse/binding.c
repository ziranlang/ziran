#include <zx.h>

static void zx_module_init(void) {
  Value api = zx_object();
  zx_set(api, "ArgumentParser",
         zx_import("../../../../modules/python-argparse/argparse.c", "ArgumentParser"));
  zxv_export("Library", api, "{ ArgumentParser: any }");
}
