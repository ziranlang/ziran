#include <zx.h>

static void zx_module_init(void) {
  Value start = zx_import("../../../modules/http/text.c", "start");
  Value poll = zx_import("../../../modules/http/text.c", "poll");
  Value sleep_ms = zx_import("../../../modules/process/process.ts", "sleep");
  Value api = zx_props("start", start, "poll", poll, "sleep", sleep_ms);
  zxv_export("Http", api,
             "{ start(req: any): any; poll(id: any): any; sleep(ms: number): void }");
}
