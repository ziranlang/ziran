#include <zx.h>

Value zx_view(void) {
  Value content =
      zx_call(zx_import("./main.tsx", "Semantic"), zx_props("on", zx_bool(0)));
  return zx_call(
      zx_import("ziran/react", "createElement"), "window",
      zx_props("title", "accessibility", "w", 320, "h", 220, "bg", "#101010"), content);
}
