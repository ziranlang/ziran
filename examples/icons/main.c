#include <zx.h>

#define REACT(name) zx_import("../../modules/react", #name)

Value zx_view(void) {
  Value content = zx_call(zx_import("./icons.tsx", "Screen"));
  return zx_call(REACT(createElement), "window",
                 zx_props("title", "Ziran icons", "w", 640, "h", 720), content);
}
