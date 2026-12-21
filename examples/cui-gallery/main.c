#include <zx.h>

static Value dark(void) {
  return zx_bool(0);
}

Value zx_view(void) {
  Value content = zx_call(zx_import("./examples.tsx", "Sampler"), dark);
  return zx_call(zx_import("ziran/react", "createElement"), "window",
                 zx_props("title", "Sampling console", "w", 640, "h", 480), content);
}
