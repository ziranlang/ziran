#include <zx.h>

Value zx_view(void) {
  Value content = zx_call(zx_import("./main.tsx", "Counter"));
  return zx_call(zx_import("ziran/react", "createElement"), "window",
                 zx_props("title", "css", "w", 260, "h", 180, "bg", "#101010"),
                 content);
}
