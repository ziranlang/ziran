#include <zx.h>

static void zx_module_init(void) {
  Value append = zx_import("ziran/statistics/samples.ts", "appendSample");
  Value average = zx_import("ziran/statistics/samples.ts", "average100");
  Value api = zx_props("appendSample", append, "average100", average);
  zxv_export("Statistics", api,
             "{ appendSample(samples: any, value: number, limit: number): void; "
             "average100(samples: any): number }");
}
