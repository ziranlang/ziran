#include <zx.h>

Value zx_view(void) {
  Value message = zxv_call0(zx_import("./handled-call.c", "probe"));
  Value create = zx_import("ziran/react", "createElement");
  return zx_call(create, "window",
                 zx_props("title", "Handled calls", "w", 620, "h", 160),
                 zx_call(create, "div", zx_props("style", "padding:24px"), message));
}
