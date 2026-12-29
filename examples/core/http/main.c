#include <zx.h>

int main(void) {
  Value start = zx_import("ziran/http/text.c", "start");
  Value poll = zx_import("ziran/http/text.c", "poll");
  Value sleep_ms = zx_import("ziran/process/process.ts", "sleep");
  Value request = zx_call(start, zx_props("url", "https://ziran.run/core", "method",
                                          "GET", "headers", zx_array(), "body", "",
                                          "timeout", 10000, "maxBytes", 524288));
  if (!zx_equal(zx_get(request, "state"), "started")) {
    zxv_print(zx_get(request, "state"));
    return 0;
  }
  Value response = zx_call(poll, zx_get(request, "id"));
  while (zx_equal(zx_get(response, "state"), "pending")) {
    zx_call(sleep_ms, 10);
    response = zx_call(poll, zx_get(request, "id"));
  }
  if (zx_equal(zx_get(response, "state"), "done")) {
    zxv_print(zx_get(response, "status"));
  } else {
    zxv_print(zx_get(response, "state"));
  }
  return 0;
}
